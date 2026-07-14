# Codex CLI 采集器
# 数据来源：~/.codex/sessions/YYYY/MM/DD/rollout-*.jsonl 会话日志（旁路解析，
# Codex 无 statusline 钩子）。
#   模型名   ← 日志中最后一次出现的 "model":"..."
#   上下文%  ← 最后一条 token_count 事件：last_token_usage.input_tokens
#              ÷ model_context_window（input_tokens 即当前完整上下文大小）
#   活动判定 ← 文件 mtime 落在工作窗口内
# 注意：日志格式随 Codex 版本可能变化（当前基于 codex-cli 0.144.x 实测）。

import json
import time

from . import Collector
from .. import config
from ..models import SessionInfo, ToolStatus
from ..procutil import process_alive

_SCAN_INTERVAL = 2.0


class CodexCollector(Collector):
    tool = "codex"

    def __init__(self):
        super().__init__()
        self._last_scan = 0.0
        # 每个文件解析开销不小，按 (mtime, size) 缓存解析结果
        self._parse_cache: dict[str, tuple[tuple, str, int]] = {}

    def _fresh_files(self, now: float):
        root = config.CODEX_SESSIONS_DIR
        if not root.is_dir():
            return []
        out = []
        # 目录按 年/月/日 组织，只扫最近两天的目录，避免遍历全部历史
        for day_dir in sorted(root.glob("*/*/*"))[-2:]:
            for f in day_dir.glob("rollout-*.jsonl"):
                try:
                    mtime = f.stat().st_mtime
                except OSError:
                    continue
                if now - mtime <= config.CODEX_SESSION_FRESH:
                    out.append((f, mtime))
        return out

    def _parse(self, path, mtime) -> tuple[str, int]:
        """返回 (模型名, 上下文百分比)，带缓存"""
        try:
            size = path.stat().st_size
        except OSError:
            size = 0
        key = str(path)
        cached = self._parse_cache.get(key)
        stamp = (mtime, size)
        if cached and cached[0] == stamp:
            return cached[1], cached[2]

        model, pct = "", 0
        try:
            # 只读文件尾部 256KB：模型名和最新 token_count 都在近端
            with open(path, "rb") as fh:
                fh.seek(max(0, size - 256 * 1024))
                tail = fh.read().decode("utf-8", errors="ignore")
            for line in reversed(tail.splitlines()):
                if not model and '"model":"' in line:
                    i = line.find('"model":"') + len('"model":"')
                    model = line[i:line.find('"', i)]
                if not pct and '"token_count"' in line:
                    try:
                        payload = json.loads(line).get("payload", {})
                        info = payload.get("info") or {}
                        used = (info.get("last_token_usage") or {}).get("input_tokens")
                        window = info.get("model_context_window")
                        if used and window:
                            pct = max(0, min(100, round(used * 100 / window)))
                    except (json.JSONDecodeError, TypeError, ValueError):
                        pass
                if model and pct:
                    break
        except OSError:
            pass
        self._parse_cache[key] = (stamp, model, pct)
        return model, pct

    def poll(self, now: float) -> ToolStatus:
        if now - self._last_scan >= _SCAN_INTERVAL:
            self._last_scan = now
            seen = set()
            for f, mtime in self._fresh_files(now):
                sid = f.stem
                seen.add(sid)
                info = self.state.sessions.get(sid) or SessionInfo(session_id=sid)
                info.last_update = mtime
                info.model, info.context_pct = self._parse(f, mtime)
                self.state.sessions[sid] = info
            for sid in list(self.state.sessions):
                if sid not in seen:
                    del self.state.sessions[sid]
        return self.state.aggregate(
            now,
            working_window=config.WORKING_WINDOW,
            expire=config.CODEX_SESSION_FRESH,
            process_alive=process_alive("codex"),
            sweat_pct=config.CTX_SWEAT_PCT,
        )
