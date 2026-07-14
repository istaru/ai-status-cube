# 对话字幕服务（A6）：语音链路（阶段四）或任何脚本把 ASR 文本 / AI 回复
# POST 到 /chat，这里聚合成字幕页数据推给摆件。摆件只渲染，不参与对话逻辑。
# 对话静默超过 CHAT_PAGE_HOLD 秒后自动退出字幕页，回到正常页面轮换。

import threading
import time
from collections import deque

from . import config

CHAT_STATES = ("listening", "thinking", "speaking")  # 聆听 / 思考 / 回答


class ChatService:
    def __init__(self):
        self._lock = threading.Lock()
        self._state = "listening"
        self._lines = deque(maxlen=config.CHAT_MAX_LINES)
        self._last_event = 0.0

    def ingest(self, payload: dict) -> bool:
        """一条字幕事件：{"state": 聆听/思考/回答, "role": "user"/"assistant",
        "text": "..."}；state 与 text 至少要有一个，返回是否接受"""
        state = payload.get("state")
        text = str(payload.get("text") or "").strip()
        if state not in CHAT_STATES and not text:
            return False
        with self._lock:
            if state in CHAT_STATES:
                self._state = state
            if text:
                role = "user" if payload.get("role") == "user" else "assistant"
                self._lines.append({"role": role, "text": text[:200]})
            self._last_event = time.time()
        return True

    def get(self, now: float):
        """对话进行中返回字幕页数据，静默超时返回 None（= 不占用页面）"""
        with self._lock:
            if now - self._last_event > config.CHAT_PAGE_HOLD:
                return None
            return {"state": self._state, "lines": list(self._lines)}
