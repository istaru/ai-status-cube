# Gemini CLI 采集器
# 本机尚未安装 gemini CLI，按其公开仓库的本地数据布局预实现（装好后如有出入再修）：
#   活动判定 ← ~/.gemini/tmp/<project_hash>/logs.json 的 mtime（Gemini CLI 每条
#              用户输入都会追加写进该文件，mtime 即该项目会话的最近活动时刻）
#   模型名   ← ~/.gemini/settings.json 的 "model" 配置（CLI 不把模型名写进本地
#              日志；settings 里也没配置时显示空，摆件端显示为「—」）
#   上下文%  ← 本地日志不含 token 用量，暂无来源，恒为 0
# 注意：~/.gemini 目录同时被 Antigravity IDE 使用（antigravity* 子目录），
# 本采集器只认 tmp/ 下的 CLI 会话，不会把 IDE 数据误判成会话。

import json

from .base import Collector
from ...entities.tool_status import SessionInfo, ToolStatus

_SCAN_INTERVAL = 2.0
_SETTINGS_TTL = 60.0  # 模型名来自配置文件，变化极少，1 分钟重读一次足够


class GeminiCollector(Collector):
    tool = "gemini"

    def __init__(self, probe, tmp_dir, settings_path, session_fresh,
                 working_window, sweat_pct, sweat_clear_pct):
        super().__init__(probe)
        self._tmp_dir = tmp_dir
        self._settings_path = settings_path
        self._session_fresh = session_fresh
        self._working_window = working_window
        self._sweat_pct = sweat_pct
        self._sweat_clear_pct = sweat_clear_pct
        self._last_scan = 0.0
        self._model_cache = (0.0, "")  # type: tuple

    def _model(self, now: float) -> str:
        stamp, model = self._model_cache
        if now - stamp < _SETTINGS_TTL:
            return model
        model = ""
        try:
            data = json.loads(self._settings_path.read_text("utf-8"))
            raw = data.get("model")
            if isinstance(raw, str):
                model = raw
            elif isinstance(raw, dict):  # 新版把模型配置嵌套成对象
                model = raw.get("name") or ""
        except (OSError, json.JSONDecodeError, AttributeError):
            pass
        self._model_cache = (now, model)
        return model

    def poll(self, now: float) -> ToolStatus:
        if now - self._last_scan >= _SCAN_INTERVAL:
            self._last_scan = now
            model = self._model(now)
            seen = set()
            root = self._tmp_dir
            if root.is_dir():
                # 每个项目一个 hash 目录，logs.json 新鲜即视为一个开着的会话
                for log in root.glob("*/logs.json"):
                    try:
                        mtime = log.stat().st_mtime
                    except OSError:
                        continue
                    if now - mtime > self._session_fresh:
                        continue
                    sid = log.parent.name
                    seen.add(sid)
                    info = self.state.sessions.get(sid) or SessionInfo(session_id=sid)
                    info.last_update = mtime
                    info.model = model
                    self.state.sessions[sid] = info
            for sid in list(self.state.sessions):
                if sid not in seen:
                    del self.state.sessions[sid]
        return self.aggregate(
            now,
            working_window=self._working_window,
            expire=self._session_fresh,
            process_alive=self._probe.is_alive("gemini"),
            sweat_pct=self._sweat_pct,
            sweat_clear_pct=self._sweat_clear_pct,
        )
