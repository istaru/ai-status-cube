# 领域实体：采集器会话集合的聚合规则（Collector State）
# 一个采集器插件维护的会话集合，「清理过期 → 推导状态 → 推导表情」这套
# 企业业务规则统一在这里实现。纯逻辑，不碰进程/文件/网络——是否存活、
# 各阈值都由外层（用例/适配器）注入。

from dataclasses import dataclass, field

from .tool_status import ToolStatus


@dataclass
class CollectorState:
    """一个采集器插件维护的会话集合，聚合逻辑统一在这里实现"""
    tool: str
    sessions: dict = field(default_factory=dict)  # session_id -> SessionInfo
    error_until: float = 0.0   # 报错皱眉的保持截止时刻（Unix 时间，0 = 无报错）
    sweat_latched: bool = False  # 冒汗状态锁存，避免上下文在阈值附近反复切表情

    def aggregate(self, now: float, working_window: float, expire: float,
                  process_alive: bool, sweat_pct: int = 80,
                  sweat_clear_pct: int = 75) -> ToolStatus:
        """聚合：清理过期会话 → 推导状态 → 推导表情"""
        self._cleanup_expired(now, expire)
        st = self._derive_status(now, working_window, process_alive)
        st.mood = self._derive_mood(
            now, st.status, st.context_pct, sweat_pct, sweat_clear_pct)
        return st

    def _cleanup_expired(self, now: float, expire: float):
        """移除超过 expire 秒无更新的会话（时间由调用方注入，实体不读时钟）"""
        for sid in [s for s, info in self.sessions.items()
                    if now - info.last_update > expire]:
            del self.sessions[sid]

    def _derive_status(self, now: float, working_window: float,
                       process_alive: bool) -> ToolStatus:
        """推导：working / idle / offline + 模型/上下文/会话数"""
        st = ToolStatus(tool=self.tool)
        if not process_alive or not self.sessions:
            st.status = "offline" if not process_alive else "idle"
            st.sessions = len(self.sessions) if process_alive else 0
            return st
        st.sessions = len(self.sessions)
        recent = max(self.sessions.values(), key=lambda s: s.last_update)
        st.model = recent.model
        st.context_pct = recent.context_pct
        working = any(now - s.last_update <= working_window
                      for s in self.sessions.values())
        st.status = "working" if working else "idle"
        return st

    def _derive_mood(self, now: float, status: str,
                     context_pct: int, sweat_pct: int,
                     sweat_clear_pct: int) -> str:
        """表情优先级：报错皱眉 > 上下文快满冒汗 > 工作 > 睡眠。
        冒汗进入和退出使用不同阈值，防止上下文在 80% 附近波动时反复重播动画。
        """
        if now < self.error_until:
            return "error"
        if self.sweat_latched:
            if context_pct <= sweat_clear_pct:
                self.sweat_latched = False
        elif context_pct >= sweat_pct:
            self.sweat_latched = True
        if self.sweat_latched:
            return "sweat"
        return "work" if status == "working" else "sleep"
