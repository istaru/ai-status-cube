# 领域实体：对话字幕聚合规则（Chat Log）
# 把逐条字幕事件聚合成字幕页数据的纯逻辑：状态机 + 最近 N 条环形缓冲 +
# 静默超时判定。不含线程锁、不读时钟——并发与「现在几点」由外层适配器注入。

from collections import deque

CHAT_STATES = ("listening", "thinking", "speaking")  # 聆听 / 思考 / 回答


class ChatLog:
    def __init__(self, max_lines: int):
        self._state = "listening"
        self._lines = deque(maxlen=max_lines)
        self._last_event = 0.0

    def ingest(self, payload: dict, now: float) -> bool:
        """一条字幕事件：{"state": 聆听/思考/回答, "role": "user"/"assistant",
        "text": "..."}；state 与 text 至少要有一个，返回是否接受"""
        state = payload.get("state")
        text = str(payload.get("text") or "").strip()
        if state not in CHAT_STATES and not text:
            return False
        if state in CHAT_STATES:
            self._state = state
        if text:
            role = "user" if payload.get("role") == "user" else "assistant"
            self._lines.append({"role": role, "text": text[:200]})
        self._last_event = now
        return True

    def snapshot(self, now: float, hold: float):
        """对话进行中返回字幕页数据，静默超过 hold 秒返回 None（= 不占用页面）"""
        if now - self._last_event > hold:
            return None
        return {"state": self._state, "lines": list(self._lines)}
