# 适配器：喇叭测试指令的线程安全暂存与状态帧投递。

import threading
import time
import uuid

from ... import config
from ...use_cases.interfaces import SpeakerTestCommandFeed, SpeakerTestCommandSink


class SpeakerTestService(SpeakerTestCommandFeed, SpeakerTestCommandSink):
    def __init__(self, ttl_seconds: float = None):
        self._ttl_seconds = ttl_seconds or config.SPEAKER_TEST_COMMAND_TTL
        self._lock = threading.Lock()
        self._pending = None

    def enqueue(self) -> str:
        command_id = f"speaker-test-{int(time.time())}-{uuid.uuid4().hex[:8]}"
        with self._lock:
            self._pending = (command_id, time.time())
        print(f"[speaker-test] 已排队：{command_id}")
        return command_id

    def get(self, now: float):
        with self._lock:
            if self._pending is None:
                return None
            command_id, created_at = self._pending
            if now - created_at > self._ttl_seconds:
                self._pending = None
                print(f"[speaker-test] 指令已过期：{command_id}")
                return None
            return {"id": command_id, "clip": "default"}
