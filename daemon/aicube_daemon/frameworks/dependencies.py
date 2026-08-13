# 第④层 · 依赖注入工厂（Dependencies / Composition Root）
# 依赖注入唯一发生的地方：由外向内装配 ③adapters → ②use_cases，然后运行。
# 除了这里，任何模块都不 import 比自己更外层的东西——这保证了 Clean
# Architecture 的依赖规则「源代码依赖只能从外向内」。

from .. import config
from ..adapters.collectors.claude import ClaudeCollector
from ..adapters.collectors.codex import CodexCollector
from ..adapters.collectors.collector_group import CollectorGroup
from ..adapters.collectors.gemini import GeminiCollector
from ..adapters.collectors.grok import GrokCollector
from ..adapters.controllers.device_controller import DeviceReportController
from ..adapters.controllers.device_server import start_device_server
from ..adapters.controllers.ingest_controller import IngestController
from ..adapters.controllers.ingest_server import start_ingest_server
from ..adapters.gateways.process_list import ProcessList
from ..adapters.gateways.process_probe import CachedProcessProbe
from ..adapters.gateways.system_clock import SystemClock
from ..adapters.gateways.system_probe import PlatformSystemProbe
from ..adapters.gateways.sysmon_gateway import SysMonGateway
from ..adapters.gateways.weather_gateway import WeatherGateway
from ..adapters.gateways.weather_source import OpenMeteoSource
from ..adapters.repositories.firmware_catalog import DiskFirmwareCatalog
from ..adapters.repositories.firmware_store import DiskFirmwareStore
from ..adapters.services.beacon_service import start_beacon
from ..adapters.services.chat_service import ChatService
from ..adapters.services.audio_service import AudioService
from ..adapters.services.asr_service import WhisperCppRecognizer
from ..adapters.services.frame_serializer import to_line
from ..adapters.services.push_service import TcpPushServer
from ..adapters.services.speaker_test_service import SpeakerTestService
from ..adapters.services.voice_command_service import VoiceCommandService
from ..use_cases.build_state_frame import BuildStateFrame, FrameSettings
from ..use_cases.ingest import IngestAudio, IngestChat, MarkToolError
from ..use_cases.run_loop import RunDaemonLoop


def _frame_settings() -> FrameSettings:
    """从 config 读出组帧阈值，注入进用例——config 只被最外层碰。"""
    return FrameSettings(
        night_start=config.NIGHT_START,
        night_end=config.NIGHT_END,
        brightness_day=config.BRIGHTNESS_DAY,
        brightness_night=config.BRIGHTNESS_NIGHT,
        battery_low=config.BATTERY_LOW,
        battery_low_clear=config.BATTERY_LOW_CLEAR,
    )


def _collector_settings():
    return {
        "working_window": config.WORKING_WINDOW,
        "sweat_pct": config.CTX_SWEAT_PCT,
        "sweat_clear_pct": config.CTX_SWEAT_CLEAR_PCT,
    }


def run():
    # 具体实现（原始 I/O 与系统访问）
    process_list = ProcessList()
    firmware_store = DiskFirmwareStore(config.FIRMWARE_DIST_DIR,
                                       config.FIRMWARE_BUILD_PATH)
    clock = SystemClock()
    collector_settings = _collector_settings()

    # ③ 接口适配器
    probe = CachedProcessProbe(process_list)
    registry = CollectorGroup([
        ClaudeCollector(probe, config.CLAUDE_PROJECTS_DIR,
                        config.CLAUDE_SESSION_FRESH, **collector_settings),
        CodexCollector(probe, config.CODEX_SESSIONS_DIR,
                       config.CODEX_SESSION_FRESH, **collector_settings),
        GeminiCollector(probe, config.GEMINI_TMP_DIR, config.GEMINI_SETTINGS,
                        config.GEMINI_SESSION_FRESH, **collector_settings),
        GrokCollector(probe)], config.TOOL_SLOTS)
    weather = WeatherGateway(
        OpenMeteoSource(config.FIXED_LOCATION),
        config.WEATHER_REFRESH, config.WEATHER_RETRY)
    sysmon = SysMonGateway(PlatformSystemProbe())
    chat = ChatService(config.CHAT_MAX_LINES, config.CHAT_PAGE_HOLD)
    audio = AudioService(config.AUDIO_CAPTURE_DIR, config.AUDIO_MAX_SECONDS)
    speaker_tests = SpeakerTestService(config.SPEAKER_TEST_COMMAND_TTL)
    recognizer = WhisperCppRecognizer(
        config.WHISPER_CPP_COMMAND, config.WHISPER_MODEL_PATH,
        config.WHISPER_LANGUAGE, config.WHISPER_TIMEOUT_SECONDS)
    voice_commands = VoiceCommandService(recognizer, speaker_tests)
    firmware_catalog = DiskFirmwareCatalog(firmware_store,
                                           config.HTTP_DEVICE_PORT)
    push = TcpPushServer(encode=to_line, port=config.TCP_PUSH_PORT)
    ingest_controller = IngestController(
        MarkToolError(registry), IngestChat(chat),
        IngestAudio(audio, voice_commands), config.ERROR_FACE_HOLD)

    # ② 应用业务规则
    build_frame = BuildStateFrame(firmware_catalog, _frame_settings())
    loop = RunDaemonLoop(registry, weather, sysmon, chat, build_frame, push,
                         clock, interval=config.PUSH_INTERVAL,
                         speaker_test=speaker_tests)

    # 接线并启动各服务
    push.start()
    start_ingest_server(ingest_controller, config.HTTP_INGEST_BIND,
                        config.HTTP_INGEST_PORT, config.AUDIO_MAX_BYTES)
    start_beacon(config.UDP_BEACON_MAGIC, config.TCP_PUSH_PORT,
                 config.UDP_BEACON_PORT, config.UDP_BEACON_INTERVAL)
    start_device_server(firmware_store, DeviceReportController().report,
                        config.HTTP_DEVICE_PORT)

    print(f"[main] 采集器已启动: TCP推送 :{config.TCP_PUSH_PORT} | "
          f"HTTP接收 :{config.HTTP_INGEST_PORT} | UDP广播 :{config.UDP_BEACON_PORT} | "
          f"设备口 :{config.HTTP_DEVICE_PORT}")
    manifest = firmware_catalog.load_manifest()
    if manifest:
        print(f"[ota] 已发布固件 {manifest['version']} "
              f"({manifest['sha256'][:12]}, {manifest['size'] / 1024:.0f}KB)")
    else:
        print("[ota] 未发布任何固件，摆件不会升级。发布：python3 -m aicube_daemon publish")

    loop.run()
