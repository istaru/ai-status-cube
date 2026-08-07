# 适配器：入站控制器（Ingest Controller）
# 把 HTTP 驱动交来的、已解析的 JSON 载荷翻译成用例调用，返回 bool（成/败），
# HTTP 状态码映射由驱动负责。控制器不认 socket，用例不认 HTTP。

import time

from ... import config
from ...entities.audio import PcmClip


def _header(headers: dict, name: str) -> str:
    wanted = name.lower()
    for key, value in headers.items():
        if key.lower() == wanted:
            return str(value).strip()
    raise ValueError(f"缺少请求头 {name}")


def _int_header(headers: dict, name: str) -> int:
    value = _header(headers, name)
    try:
        return int(value)
    except ValueError as exc:
        raise ValueError(f"请求头 {name} 必须是整数") from exc


def _pcm_clip_from_headers(pcm: bytes, headers: dict) -> PcmClip:
    """把 HTTP 请求头翻译成领域对象 PcmClip；解析失败抛 ValueError。"""
    return PcmClip(
        pcm=pcm,
        content_type=_header(headers, "Content-Type"),
        sample_rate=_int_header(headers, "X-Audio-Sample-Rate"),
        channels=_int_header(headers, "X-Audio-Channels"),
        sample_width=_int_header(headers, "X-Audio-Sample-Width"))


class IngestController:
    def __init__(self, ingest_statusline, mark_error, ingest_chat,
                 ingest_audio=None):
        self._ingest_statusline = ingest_statusline
        self._mark_error = mark_error
        self._ingest_chat = ingest_chat
        self._ingest_audio = ingest_audio

    def statusline(self, payload: dict) -> bool:
        return self._ingest_statusline(payload)

    def event(self, payload: dict) -> bool:
        # {"tool": "claude", "event": "error"} → 该工具皱眉 ERROR_FACE_HOLD 秒
        if payload.get("event") != "error":
            return False
        return self._mark_error(payload.get("tool"), time.time(),
                                config.ERROR_FACE_HOLD)

    def chat(self, payload: dict) -> bool:
        # {"state": "listening|thinking|speaking", "role": "user|assistant",
        #  "text": "..."} → 摆件切到字幕页并滚动显示
        return self._ingest_chat(payload)

    def audio(self, pcm: bytes, headers: dict):
        if self._ingest_audio is None:
            return None
        return self._ingest_audio(_pcm_clip_from_headers(pcm, headers))
