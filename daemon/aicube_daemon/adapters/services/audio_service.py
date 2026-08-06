# 适配器：语音 PCM 持久化服务。
# 当前阶段先完成上行边界和 WAV 调试产物；ASR 在下一阶段接入同一个 receipt。

import datetime
import os
import uuid
import wave
from dataclasses import dataclass
from pathlib import Path

from ... import config
from ...entities.audio import validate_pcm
from ...use_cases.interfaces import AudioFeed


@dataclass(frozen=True)
class AudioReceipt:
    audio_id: str
    bytes: int
    duration_ms: int

    def to_dict(self) -> dict:
        return {
            "id": self.audio_id,
            "bytes": self.bytes,
            "duration_ms": self.duration_ms,
        }


class AudioService(AudioFeed):
    def __init__(self, capture_dir: Path = None, max_seconds: int = None):
        self._capture_dir = Path(capture_dir or config.AUDIO_CAPTURE_DIR)
        self._max_seconds = max_seconds or config.AUDIO_MAX_SECONDS

    def ingest(self, pcm: bytes, headers: dict) -> AudioReceipt:
        content_type = self._header(headers, "Content-Type")
        sample_rate = self._int_header(headers, "X-Audio-Sample-Rate")
        channels = self._int_header(headers, "X-Audio-Channels")
        sample_width = self._int_header(headers, "X-Audio-Sample-Width")
        duration_ms = validate_pcm(
            pcm, content_type, sample_rate, channels, sample_width,
            self._max_seconds)

        self._capture_dir.mkdir(parents=True, exist_ok=True)
        timestamp = datetime.datetime.now(datetime.timezone.utc).strftime(
            "%Y%m%d-%H%M%S")
        audio_id = f"{timestamp}-{uuid.uuid4().hex[:12]}"
        target = self._capture_dir / f"{audio_id}.wav"
        temporary = self._capture_dir / f".{audio_id}.wav.tmp"
        try:
            with wave.open(str(temporary), "wb") as wav:
                wav.setnchannels(channels)
                wav.setsampwidth(sample_width)
                wav.setframerate(sample_rate)
                wav.writeframes(pcm)
            os.replace(temporary, target)
        except Exception:
            try:
                temporary.unlink()
            except FileNotFoundError:
                pass
            raise

        receipt = AudioReceipt(audio_id, len(pcm), duration_ms)
        print(f"[audio] 已保存 {receipt.audio_id}: {receipt.bytes} bytes, "
              f"{receipt.duration_ms}ms")
        return receipt

    @staticmethod
    def _header(headers: dict, name: str) -> str:
        wanted = name.lower()
        for key, value in headers.items():
            if key.lower() == wanted:
                return str(value).strip()
        raise ValueError(f"缺少请求头 {name}")

    @classmethod
    def _int_header(cls, headers: dict, name: str) -> int:
        value = cls._header(headers, name)
        try:
            return int(value)
        except ValueError as exc:
            raise ValueError(f"请求头 {name} 必须是整数") from exc
