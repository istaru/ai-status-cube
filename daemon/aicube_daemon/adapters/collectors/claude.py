# Claude Code 采集器
# 数据来源：Claude Code 的官方 statusLine 钩子。用户侧的包装脚本
# （hooks/claude-statusline-forward.sh）把每次刷新的 JSON 原样 POST 到
# 本 daemon 的 HTTP 接收端口，这里按 session_id 归档为会话。
# 推送是被动的：Claude 空闲时不刷新 statusline，恰好构成「空闲」判定依据。

import threading
import time

from .base import Collector
from ... import config
from ...entities.tool_status import SessionInfo, ToolStatus


class ClaudeCollector(Collector):
    tool = "claude"

    def __init__(self, probe):
        super().__init__(probe)
        self._lock = threading.Lock()

    def ingest(self, payload: dict):
        """HTTP 接收线程调用：一条 statusLine JSON 进来"""
        sid = payload.get("session_id") or "default"
        model = (payload.get("model") or {}).get("display_name") or ""
        ctx = (payload.get("context_window") or {}).get("used_percentage")
        with self._lock:
            info = self.state.sessions.get(sid) or SessionInfo(session_id=sid)
            info.last_update = time.time()
            if model:
                info.model = model
            if ctx is not None:
                info.context_pct = max(0, min(100, round(float(ctx))))
            self.state.sessions[sid] = info

    def poll(self, now: float) -> ToolStatus:
        with self._lock:
            return self.state.aggregate(
                now,
                working_window=config.WORKING_WINDOW,
                expire=config.SESSION_EXPIRE,
                process_alive=self._probe.is_alive("claude"),
                sweat_pct=config.CTX_SWEAT_PCT,
            )
