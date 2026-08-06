# 用例：接收外部事件（Ingest）
# HTTP 控制器把解析好的载荷交给这些用例；用例只认端口，不认 HTTP。
# 三条入站：Claude statusLine、报错打点、对话字幕。

from .interfaces import AudioFeed, ChatFeed, ToolStatusRegistry


class IngestStatusLine:
    """把一条 Claude statusLine JSON 路由给 claude 采集器。"""

    def __init__(self, registry: ToolStatusRegistry):
        self._registry = registry

    def __call__(self, payload: dict) -> bool:
        return self._registry.ingest_statusline(payload)


class MarkToolError:
    """报错事件打点：让对应工具皱眉 hold 秒。返回是否命中已知工具。"""

    def __init__(self, registry: ToolStatusRegistry):
        self._registry = registry

    def __call__(self, tool: str, now: float, hold: float) -> bool:
        return self._registry.mark_error(tool, now, hold)


class IngestChat:
    """把一条字幕事件交给对话字幕聚合。"""

    def __init__(self, chat: ChatFeed):
        self._chat = chat

    def __call__(self, payload: dict) -> bool:
        return self._chat.ingest(payload)


class IngestAudio:
    """把一段原始 PCM 交给音频端口。"""

    def __init__(self, audio: AudioFeed):
        self._audio = audio

    def __call__(self, pcm: bytes, headers: dict):
        return self._audio.ingest(pcm, headers)
