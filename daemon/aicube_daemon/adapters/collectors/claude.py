# Claude Code 采集器
# 数据来源：~/.claude/projects/<项目>/<session>.jsonl 会话日志（旁路解析）。
#   模型名 ← assistant 事件的 message.model
#   活动判定 ← 文件 mtime
# Claude 日志没有 statusLine 提供的可靠 context_window.used_percentage，
# 所以上下文占用暂记 0，不用猜模型上下文窗口。

import json

from .base import Collector
from ...entities.tool_status import SessionInfo, ToolStatus

_SCAN_INTERVAL = 2.0


class ClaudeCollector(Collector):
    tool = "claude"

    def __init__(self, probe, projects_dir, session_fresh, working_window,
                 sweat_pct, sweat_clear_pct):
        super().__init__(probe)
        self._projects_dir = projects_dir
        self._session_fresh = session_fresh
        self._working_window = working_window
        self._sweat_pct = sweat_pct
        self._sweat_clear_pct = sweat_clear_pct
        self._last_scan = 0.0
        self._parse_cache = {}

    def _fresh_files(self, now: float):
        root = self._projects_dir
        if not root.is_dir():
            return []
        out = []
        for path in root.glob("*/*.jsonl"):
            try:
                mtime = path.stat().st_mtime
            except OSError:
                continue
            if now - mtime <= self._session_fresh:
                out.append((path, mtime))
        return out

    def _parse(self, path, mtime):
        try:
            size = path.stat().st_size
        except OSError:
            size = 0
        key = str(path)
        stamp = (mtime, size)
        cached = self._parse_cache.get(key)
        if cached and cached[0] == stamp:
            return cached[1], cached[2]

        session_id = path.stem
        model = ""
        try:
            with open(path, "rb") as fh:
                fh.seek(max(0, size - 256 * 1024))
                tail = fh.read().decode("utf-8", errors="ignore")
            for line in reversed(tail.splitlines()):
                try:
                    item = json.loads(line)
                except json.JSONDecodeError:
                    continue
                session_id = item.get("sessionId") or item.get("session_id") or session_id
                message = item.get("message") or {}
                model = message.get("model") or item.get("model") or ""
                if model:
                    break
        except OSError:
            pass
        self._parse_cache[key] = (stamp, session_id, model)
        return session_id, model

    def poll(self, now: float) -> ToolStatus:
        if now - self._last_scan >= _SCAN_INTERVAL:
            self._last_scan = now
            seen = set()
            for path, mtime in self._fresh_files(now):
                session_id, model = self._parse(path, mtime)
                seen.add(session_id)
                info = self.state.sessions.get(session_id) or SessionInfo(session_id=session_id)
                info.last_update = mtime
                if model:
                    info.model = model
                self.state.sessions[session_id] = info
            for session_id in list(self.state.sessions):
                if session_id not in seen:
                    del self.state.sessions[session_id]
        return self.aggregate(
            now,
            working_window=self._working_window,
            expire=self._session_fresh,
            process_alive=self._probe.is_alive("claude"),
            sweat_pct=self._sweat_pct,
            sweat_clear_pct=self._sweat_clear_pct)
