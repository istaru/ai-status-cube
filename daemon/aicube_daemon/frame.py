# 状态帧（State Frame）模块：每秒推给摆件的那条 JSON 的唯一权威定义。
# 「决定推什么」的全部展示决策都住在这里——页面决策、电量横幅滞回、
# 背光亮度、工具过滤、帧组装；main.run() 只负责接线与节拍。
# 协议字段速查见 daemon/README.md「推送协议」小节（以本文件的组装代码为准）。

import datetime
from dataclasses import dataclass

from . import config
from . import firmware_dist

WEEKDAYS = ["周一", "周二", "周三", "周四", "周五", "周六", "周日"]
# ASCII 日期：现在只剩开机节日彩蛋在用（固件按 "MM-DD" 开头解析月日），
# 页脚已改吃 date_full / time_full。改 date_ascii 的格式会让彩蛋静默失效。
WEEKDAYS_EN = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"]


@dataclass
class FrameData:
    """tick() 的单参数输入——把 6 个位置参数包成一个命名域的数据类。
    所有字段都可选（缺省 None），测试只设置关心的字段即可。"""
    now: float = 0.0
    dt: datetime.datetime = None
    tools: list = None
    weather: dict = None
    system: dict = None
    chat: dict = None


def brightness_for(hour: int) -> int:
    """夜间模式（A7）：NIGHT_START~NIGHT_END 之间降背光，其余时段全亮"""
    night = hour >= config.NIGHT_START or hour < config.NIGHT_END
    return config.BRIGHTNESS_NIGHT if night else config.BRIGHTNESS_DAY


def pick_page(has_tools: bool) -> str:
    """常规页面决策：有 AI 工具看总览，无 AI 工具看屏保。"""
    return "overview" if has_tools else "saver"


class FrameBuilder:
    """跨帧状态（横幅滞回锁存）藏在实例里；时间一律由调用方注入。

    唯一入口：tick(data: FrameData) → 状态帧 dict
    """

    def __init__(self, now: float = 0.0):
        self._battery_low_latched = False  # 低电横幅的滞回锁存

    def _banner(self, system: dict):
        """电量横幅（A4）：低电用滞回避免在阈值附近闪烁"""
        bat = (system or {}).get("battery")
        if not bat:
            return None
        if bat["pct"] <= config.BATTERY_LOW and not bat["plugged"]:
            self._battery_low_latched = True
        elif bat["plugged"] or bat["pct"] > config.BATTERY_LOW_CLEAR:
            self._battery_low_latched = False
        if self._battery_low_latched:
            return {"level": "warn", "text": f"电量 {bat['pct']}%，请充电"}
        if bat["pct"] >= 100 and bat["plugged"]:
            return {"level": "ok", "text": "已充满，请拔充电器"}
        return None

    def tick(self, now: float = 0.0, dt: "datetime.datetime" = None,
             tools: list = None, weather=None, system=None, chat=None):
        """[[deprecated]] 旧签名保留向后兼容。新代码请用 tick(data: FrameData)。"""
        return self._assemble(now, dt, tools or [], weather, system, chat)

    def __call__(self, data: FrameData):
        """组装一帧。接收 FrameData 单参数。"""
        if data.dt is None:
            data.dt = datetime.datetime.now()
        return self._assemble(
            data.now, data.dt,
            data.tools or [], data.weather, data.system, data.chat)

    def _assemble(self, now: float, dt: "datetime.datetime", tools: list,
                  weather, system, chat) -> dict:
        """内部组装，签名与旧 tick 相同"""
        visible = [t for t in tools if t.status != "offline"]
        brightness = brightness_for(dt.hour)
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
            "alert": self._banner(system),
            "chat": chat,
            "brightness": brightness,
            # OTA：已发布固件的 SHA256/大小/版本/端口。没发布过就是 None，
            # 摆件见 None 直接跳过。判定升不升级只看 sha256（内容寻址），
            # version 仅供显示。见 docs/adr/0005-OTA在线升级.md
            "firmware": firmware_dist.frame_field(),
        }
