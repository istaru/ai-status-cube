# 适配器：对话字幕服务（Chat Service）
# 实现 ChatFeed 端口。把线程安全、当前时钟、静默超时阈值这些「运行环境」的事
# 包在外面，聚合规则本身交给第①层实体 ChatLog。语音链路或任何脚本把 ASR 文本 /
# AI 回复 POST 到 /chat，这里聚合成字幕页数据推给摆件。摆件只渲染，不参与对话逻辑。

import threading
import time

from ...entities.chat_log import ChatLog
from ...use_cases.interfaces import ChatEventSink, ChatSnapshotFeed


class ChatService(ChatSnapshotFeed, ChatEventSink):
    def __init__(self, max_lines, page_hold):
        self._lock = threading.Lock()
        self._page_hold = page_hold
        self._log = ChatLog(max_lines=max_lines)

    def ingest(self, payload: dict) -> bool:
        with self._lock:
            return self._log.ingest(payload, time.time())

    def get(self, now: float):
        with self._lock:
            return self._log.snapshot(now, self._page_hold)
