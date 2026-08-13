# 抽象端口（Ports）：用例与外部世界之间的依赖倒置边界。
# 用例只认这些接口；采集器、天气、系统、网络推送等具体实现都在第③/④层，
# 由组合根注入。依赖方向因此永远由外向内——外层实现内层定义的接口。

from abc import ABC, abstractmethod
from typing import List, Optional

from ..entities.audio import PcmClip
from ..entities.tool_status import ToolStatus


class Clock(ABC):
    """时钟端口：用例不直接读系统时间，「现在几点」「歇一会」都经这里注入。"""

    @abstractmethod
    def now(self) -> float:
        """当前 Unix 时间（秒）。"""
        ...

    @abstractmethod
    def now_dt(self):
        """当前本地 datetime（用于组帧里的日期/时间字段）。"""
        ...

    @abstractmethod
    def sleep(self, seconds: float) -> None:
        """阻塞 seconds 秒（主循环节拍）。"""
        ...


class ProcessProbe(ABC):
    """判断某个 CLI 工具是否在运行。采集器依赖它，实现在第③层 gateways。"""

    @abstractmethod
    def is_alive(self, name: str) -> bool:
        ...


class ToolStatusFeed(ABC):
    """按摆件槽位顺序给出各 AI 工具当前状态。"""

    @abstractmethod
    def poll(self, now: float) -> List[ToolStatus]:
        ...


class ToolStatusRegistry(ToolStatusFeed):
    """在 Feed 之上，额外接收报错事件路由能力。"""

    @abstractmethod
    def mark_error(self, tool: str, now: float, hold: float) -> bool:
        ...


class WeatherProvider(ABC):
    """左上角状态栏的天气数据源，拿不到时返回 None。"""

    @abstractmethod
    def get(self) -> Optional[dict]:
        ...


class SystemMonitor(ABC):
    """CPU / 内存 / 网速 / 电池快照，拿不到时返回 None。"""

    @abstractmethod
    def get(self) -> Optional[dict]:
        ...


class ChatSnapshotFeed(ABC):
    """对话字幕页读取端口：进行中给字幕、静默超时给 None。"""

    @abstractmethod
    def get(self, now: float) -> Optional[dict]:
        ...


class ChatEventSink(ABC):
    """对话事件写入端口。"""

    @abstractmethod
    def ingest(self, payload: dict) -> bool:
        ...


class ChatFeed(ChatSnapshotFeed, ChatEventSink):
    """兼容接口：同时提供字幕读取与事件写入。"""


class AudioFeed(ABC):
    """语音 PCM 上行端口：适配器负责校验后保存或交给 ASR。"""

    @abstractmethod
    def ingest(self, clip: PcmClip):
        ...


class SpeechRecognizer(ABC):
    """把已落盘的语音 WAV 转成文本。"""

    @abstractmethod
    def transcribe(self, audio_path) -> str:
        ...


class SpeakerTestCommandSink(ABC):
    """接收固定喇叭测试意图。"""

    @abstractmethod
    def enqueue(self) -> str:
        ...


class SpeakerTestCommandFeed(ABC):
    """给状态帧提供尚未过期的一次性喇叭测试指令。"""

    @abstractmethod
    def get(self, now: float):
        ...


class VoiceCommandProcessor(ABC):
    """异步处理已落盘语音，避免阻塞摆件的 HTTP 回执。"""

    @abstractmethod
    def submit(self, audio_path):
        ...


class FirmwareCatalog(ABC):
    """已发布固件目录：给出状态帧的 firmware 字段，没发布过返回 None。"""

    @abstractmethod
    def frame_field(self) -> Optional[dict]:
        ...




class StatePublisher(ABC):
    """把组好的一帧状态推给所有已连接的摆件。"""

    @abstractmethod
    def broadcast(self, frame: dict) -> None:
        ...


class FirmwareStore(ABC):
    """固件产物持久化端口，供 OTA 设备驱动与 CLI 发布适配器使用。"""

    @abstractmethod
    def publish(self, source=None) -> dict:
        ...

    @abstractmethod
    def bin_path(self):
        ...

    @abstractmethod
    def bin_exists(self) -> bool:
        ...

    @abstractmethod
    def read_bin(self) -> bytes:
        ...

    @abstractmethod
    def read_manifest(self):
        ...
