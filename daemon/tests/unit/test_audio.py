# 语音上行的单元测试：锁定 PCM 契约与 WAV 产物。

import tempfile
import unittest
import wave
from pathlib import Path

from aicube_daemon.adapters.services.audio_service import AudioService


class TestAudioService(unittest.TestCase):
    def test_有效的16k单声道PCM会保存为WAV(self):
        with tempfile.TemporaryDirectory() as directory:
            service = AudioService(Path(directory), max_seconds=8)
            pcm = b"\x01\x00\xff\x7f" * 160

            receipt = service.ingest(pcm, {
                "Content-Type": "audio/pcm",
                "X-Audio-Sample-Rate": "16000",
                "X-Audio-Channels": "1",
                "X-Audio-Sample-Width": "2",
            })

            self.assertEqual(receipt.bytes, len(pcm))
            self.assertEqual(receipt.duration_ms, 20)
            wav_path = Path(directory) / (receipt.audio_id + ".wav")
            self.assertTrue(wav_path.exists())
            with wave.open(str(wav_path), "rb") as wav:
                self.assertEqual(wav.getframerate(), 16000)
                self.assertEqual(wav.getnchannels(), 1)
                self.assertEqual(wav.getsampwidth(), 2)
                self.assertEqual(wav.readframes(wav.getnframes()), pcm)

    def test_错误的音频格式会拒绝(self):
        with tempfile.TemporaryDirectory() as directory:
            service = AudioService(Path(directory), max_seconds=8)
            with self.assertRaises(ValueError):
                service.ingest(b"\x00\x00", {
                    "Content-Type": "audio/wav",
                    "X-Audio-Sample-Rate": "16000",
                    "X-Audio-Channels": "1",
                    "X-Audio-Sample-Width": "2",
                })

    def test_超过8秒的PCM会拒绝(self):
        with tempfile.TemporaryDirectory() as directory:
            service = AudioService(Path(directory), max_seconds=8)
            with self.assertRaises(ValueError):
                service.ingest(b"\x00\x00" * (16000 * 8 + 1), {
                    "Content-Type": "audio/pcm",
                    "X-Audio-Sample-Rate": "16000",
                    "X-Audio-Channels": "1",
                    "X-Audio-Sample-Width": "2",
                })


if __name__ == "__main__":
    unittest.main()
