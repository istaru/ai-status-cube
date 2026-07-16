# 领域模型：工具状态（Tool Status）
# 语义见项目根目录 CONTEXT.md：
#   多会话时取「最近活跃会话」的模型与上下文，附会话数角标；
#   状态灯只要任一会话工作中即为工作中。

import time

from dataclasses import dataclass, field


@dataclass
class SessionInfo:
    """某工具的一个会话快照"""
    session_id: str
    last_update: float = 0.0   # 该会话最后一次产生状态更新的 Unix 时间
    model: str = ""
    context_pct: int = 0       # 上下文占用百分比 0-100


@dataclass
class ToolStatus:
    """摆件上一行的内容"""
    tool: str                  # claude / codex / grok / gemini
    status: str = "offline"    # working / idle / offline
    model: str = ""
    context_pct: int = 0
    sessions: int = 0          # 会话数角标
    mood: str = "sleep"        # 机器人表情：work / sleep / sweat / error（A8）

    def to_dict(self) -> dict:
        return {
            "id": self.tool,
            "status": self.status,
            "model": self.model,
            "context_pct": self.context_pct,
            "sessions": self.sessions,
            "mood": self.mood,
        }


@dataclass
class CollectorState:
    """一个采集器插件维护的会话集合，聚合逻辑统一在这里实现"""
    tool: str
    sessions: dict = field(default_factory=dict)  # session_id -> SessionInfo
    error_until: float = 0.0   # 报错皱眉的保持截止时刻（Unix 时间，0 = 无报错）

    def aggregate(self, now: float, working_window: float, expire: float,
                  process_alive: bool, sweat_pct: int = 80) -> ToolStatus:
        """聚合：清理过期会话 → 推导状态 → 推导表情"""
        self._cleanup_expired(expire)
        st = self._derive_status(now, working_window, process_alive)
        st.mood = self._derive_mood(now, st.status, st.context_pct, sweat_pct)
        return st

    def _cleanup_expired(self, expire: float):
        """移除超过 expire 秒无更新的会话"""
        now = time.time()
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
                     context_pct: int, sweat_pct: int) -> str:
        """表情优先级：报错皱眉 > 上下文快满冒汗 > 工作 > 睡眠"""
        if now < self.error_until:
            return "error"
        if context_pct >= sweat_pct:
            return "sweat"
        return "work" if status == "working" else "sleep"
