# 喇叭测试指令用例测试。

import tempfile
import unittest
from pathlib import Path

from aicube_daemon.adapters.services.audio_service import AudioService
from aicube_daemon.adapters.services.speaker_test_service import SpeakerTestService
from aicube_daemon.entities.audio import PcmClip
from aicube_daemon.use_cases.ingest import IngestAudio


class FakeRecognizer:
    def __init__(self, text):
        self.text = text
        self.paths = []

    def transcribe(self, path):
        self.paths.append(Path(path))
        return self.text


class ImmediateVoiceProcessor:
    def __init__(self, recognizer, commands):
        self.recognizer = recognizer
        self.commands = commands

    def submit(self, path):
        text = self.recognizer.transcribe(path)
        if text == "播放音乐。":
            self.commands.enqueue()


class TestSpeakerTestService(unittest.TestCase):
    def test_固定意图识别后产生状态帧指令(self):
        with tempfile.TemporaryDirectory() as directory:
            recognizer = FakeRecognizer("播放音乐。")
            commands = SpeakerTestService(ttl_seconds=20)
            processor = ImmediateVoiceProcessor(recognizer, commands)
            ingest = IngestAudio(AudioService(Path(directory), 8), processor)
            receipt = ingest(PcmClip(b"\0\0" * 160, "audio/pcm", 16000, 1, 2))

            self.assertTrue(receipt.path.exists())
            self.assertEqual(len(recognizer.paths), 1)
            command = commands.get(1000000000)
            self.assertIsNotNone(command)
            self.assertEqual(command["clip"], "default")

    def test_非固定意图不产生指令(self):
        with tempfile.TemporaryDirectory() as directory:
            commands = SpeakerTestService(ttl_seconds=20)
            processor = ImmediateVoiceProcessor(FakeRecognizer("测试喇叭"), commands)
            ingest = IngestAudio(AudioService(Path(directory), 8), processor)
            ingest(PcmClip(b"\0\0" * 160, "audio/pcm", 16000, 1, 2))
            self.assertIsNone(commands.get(1000000000))


if __name__ == "__main__":
    unittest.main()
