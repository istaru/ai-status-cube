# 适配器：在 HTTP 回执返回后异步执行 ASR 和固定意图分发。

from concurrent.futures import ThreadPoolExecutor

from ...entities.voice_intent import SPEAKER_TEST_INTENT, intent_for
from ...use_cases.interfaces import VoiceCommandProcessor


class VoiceCommandService(VoiceCommandProcessor):
    def __init__(self, recognizer, speaker_tests):
        self._recognizer = recognizer
        self._speaker_tests = speaker_tests
        self._executor = ThreadPoolExecutor(max_workers=1,
                                            thread_name_prefix="voice-asr")

    def submit(self, audio_path):
        return self._executor.submit(self._process, audio_path)

    def _process(self, audio_path):
        text = self._recognizer.transcribe(audio_path)
        if intent_for(text) == SPEAKER_TEST_INTENT:
            self._speaker_tests.enqueue()
