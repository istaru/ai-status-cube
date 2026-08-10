# 固定语音意图的纯逻辑测试。

import unittest

from aicube_daemon.entities.voice_intent import (SPEAKER_TEST_INTENT,
                                                 intent_for,
                                                 normalize_asr_text)


class TestVoiceIntent(unittest.TestCase):
    def test_允许空格和标点但只认固定词(self):
        self.assertEqual(normalize_asr_text(" 播放  音乐。\n"), "播放音乐")
        self.assertEqual(normalize_asr_text("播放音樂"), "播放音乐")
        self.assertEqual(intent_for("播放 音乐。"), SPEAKER_TEST_INTENT)

    def test_近义说法不触发(self):
        self.assertIsNone(intent_for("播放测试音乐"))
        self.assertIsNone(intent_for("测试喇叭"))


if __name__ == "__main__":
    unittest.main()
