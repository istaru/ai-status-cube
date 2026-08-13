# 用例：接收外部事件（Ingest）
# 控制器把解析好的载荷（含 PcmClip）交给这些用例；用例只认端口，不认 HTTP。
# 三条入站：报错打点、对话字幕、摆件语音 PCM。

from .interfaces import AudioFeed, ChatEventSink, ToolStatusRegistry


class MarkToolError:
    """报错事件打点：让对应工具皱眉 hold 秒。返回是否命中已知工具。"""

    def __init__(self, registry: ToolStatusRegistry):
        self._registry = registry

    def __call__(self, tool: str, now: float, hold: float) -> bool:
        return self._registry.mark_error(tool, now, hold)


class IngestChat:
    """把一条字幕事件交给对话字幕聚合。"""

    def __init__(self, chat: ChatEventSink):
        self._chat = chat

    def __call__(self, payload: dict) -> bool:
        return self._chat.ingest(payload)


class IngestAudio:
    """把一段原始 PCM 交给音频端口。"""

    def __init__(self, audio: AudioFeed, voice_processor=None):
        self._audio = audio
        self._voice_processor = voice_processor

    def __call__(self, clip):
        receipt = self._audio.ingest(clip)
        if self._voice_processor is None:
            return receipt
        self._voice_processor.submit(receipt.path)
        return receipt
