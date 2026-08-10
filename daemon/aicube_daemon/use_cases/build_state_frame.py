# 用例：组装状态帧（Build State Frame）
# 每秒推给摆件的那条 JSON 的唯一权威定义。「决定推什么」的展示决策在这里
# 编排——页面决策、电量横幅滞回、背光亮度、工具过滤、帧组装。
# 规则本身住在第①层 entities.display_rules；阈值由 FrameSettings 注入、firmware
# 字段经 FirmwareCatalog 端口注入——本用例不 import config、不读时钟、不碰磁盘。
# 协议字段速查见 daemon/README.md。

import datetime
from dataclasses import dataclass
from typing import List

from ..entities.display_rules import BatteryBanner, brightness_for, pick_page
from ..entities.tool_status import ToolStatus
from .interfaces import FirmwareCatalog

WEEKDAYS = ["周一", "周二", "周三", "周四", "周五", "周六", "周日"]
# ASCII 日期：现在只剩开机节日彩蛋在用（固件按 "MM-DD" 开头解析月日），
# 页脚已改吃 date_full / time_full。改 date_ascii 的格式会让彩蛋静默失效。
WEEKDAYS_EN = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"]


@dataclass(frozen=True)
class FrameSettings:
    """组帧用到的业务阈值。由组合根从 config 读出、注入进来，
    使用例与 entities 都不必 import config。"""
    night_start: int
    night_end: int
    brightness_day: int
    brightness_night: int
    battery_low: int
    battery_low_clear: int


@dataclass
class FrameData:
    """BuildStateFrame 的单参数输入——把组帧输入包成一个命名域的数据类。
    now/dt 由调用方（主循环经 Clock）提供，本用例不读时钟。"""
    now: float = 0.0
    dt: datetime.datetime = None
    tools: List[ToolStatus] = None
    weather: dict = None
    system: dict = None
    chat: dict = None
    speaker_test: dict = None


class BuildStateFrame:
    """跨帧状态（横幅滞回锁存）藏在 BatteryBanner 实例里；时间与阈值一律注入。
    firmware 字段经 FirmwareCatalog 端口取得，本用例不感知磁盘。

    唯一入口：__call__(data: FrameData) → 状态帧 dict
    """

    def __init__(self, firmware_catalog: FirmwareCatalog, settings: FrameSettings):
        self._firmware = firmware_catalog
        self._settings = settings
        self._banner = BatteryBanner(settings.battery_low, settings.battery_low_clear)

    def tick(self, now: float = 0.0, dt: "datetime.datetime" = None,
             tools: list = None, weather=None, system=None, chat=None,
             speaker_test=None):
        """[[deprecated]] 旧签名保留向后兼容。新代码请用 __call__(data: FrameData)。"""
        return self._assemble(now, dt, tools or [], weather, system, chat,
                              speaker_test)

    def __call__(self, data: FrameData):
        """组装一帧。接收 FrameData 单参数（dt 必须由调用方提供）。"""
        return self._assemble(
            data.now, data.dt,
            data.tools or [], data.weather, data.system, data.chat,
            data.speaker_test)

    def _assemble(self, now: float, dt: "datetime.datetime", tools: list,
                  weather, system, chat, speaker_test) -> dict:
        """内部组装，签名与旧 tick 兼容并追加喇叭测试指令。"""
        s = self._settings
        visible = [t for t in tools if t.status != "offline"]
        brightness = brightness_for(dt.hour, s.night_start, s.night_end,
                                    s.brightness_day, s.brightness_night)
        page = pick_page(bool(visible))
        if chat:
            page = "chat"

        return {
            "type": "state",
            "page": page,
            "time": dt.strftime("%H:%M"),
            "date": f"{dt.year}年{dt.month}月{dt.day}日 {WEEKDAYS[dt.weekday()]}",
            "date_ascii": f"{dt.month:02d}-{dt.day:02d} {WEEKDAYS_EN[dt.weekday()]}",
            # 页脚专用（总览 / 对话两页共用那一枚）：拼出来是
            # "2026-07-21 周二 · 00:41:23"，中间的 · 由固件加，属于排版决定。
            # 单独开两个字段而不是把 time / date_ascii 改宽：time 还喂着屏保页
            # 小字时间，date_ascii 还喂着开机彩蛋的日期解析，动了都要出事。
            "date_full": f"{dt:%Y-%m-%d} {WEEKDAYS[dt.weekday()]}",
            "time_full": dt.strftime("%H:%M:%S"),
            "tools": [t.to_dict() for t in visible],
            "weather": weather,
            "system": system,
            "alert": self._banner.evaluate(system),
            "chat": chat,
            "speaker_test": speaker_test,
            "brightness": brightness,
            # OTA：已发布固件的 SHA256/大小/版本/端口。没发布过就是 None，
            # 摆件见 None 直接跳过。判定升不升级只看 sha256（内容寻址），
            # version 仅供显示。见 docs/adr/0005-OTA在线升级.md
            "firmware": self._firmware.frame_field(),
        }
