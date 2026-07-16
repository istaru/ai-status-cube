# 状态帧（State Frame）模块：每秒推给摆件的那条 JSON 的唯一权威定义。
# 「决定推什么」的全部展示决策都住在这里——页面决策、电量横幅滞回、
# 背光亮度、空闲计时、工具过滤、帧组装；main.run() 只负责接线与节拍。
# 协议字段速查见 daemon/README.md「推送协议」小节（以本文件的组装代码为准）。

import datetime

from . import config

WEEKDAYS = ["周一", "周二", "周三", "周四", "周五", "周六", "周日"]
# 真机固件无中文字库，另给一份 ASCII 日期（预览页脚 "07-13 MON" 的来源）。
# sim_cube.py 仍用上面的中文 date，两者并存互不影响。
WEEKDAYS_EN = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"]


def brightness_for(hour: int) -> int:
    """夜间模式（A7）：NIGHT_START~NIGHT_END 之间降背光，其余时段全亮"""
    night = hour >= config.NIGHT_START or hour < config.NIGHT_END
    return config.BRIGHTNESS_NIGHT if night else config.BRIGHTNESS_DAY


def pick_page(now: float, has_tools: bool, idle_for: float, brightness: int) -> str:
    """常规页面决策（对话字幕页在 FrameBuilder.tick 里凌驾）"""
    if not has_tools:
        # 一个 AI 都没在跑：总览页无内容，直接进空闲轮换
        page = "clock" if int(now // config.IDLE_PAGE_ROTATE) % 2 == 0 else "system"
    elif idle_for < config.IDLE_TO_CLOCK:
        return "overview"
    else:
        # 空闲：时钟页 ⇄ 系统页 每 IDLE_PAGE_ROTATE 秒轮换
        phase = int((idle_for - config.IDLE_TO_CLOCK) // config.IDLE_PAGE_ROTATE)
        page = "clock" if phase % 2 == 0 else "system"
    # 深夜屏保（A10）：夜间的空闲轮换整体让位给低亮度呼吸屏保
    if config.SAVER_AT_NIGHT and brightness < config.BRIGHTNESS_DAY:
        page = "saver"
    return page


class FrameBuilder:
    """跨帧状态（横幅滞回锁存、空闲计时）藏在实例里；时间一律由调用方注入。

    唯一入口：tick(now, dt, tools, weather, system, chat) → 状态帧 dict
    """

    def __init__(self, now: float = 0.0):
        self._last_activity = now      # 最后一次有任何工具处于工作中的时刻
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

    def tick(self, now: float, dt: "datetime.datetime", tools: list,
             weather, system, chat) -> dict:
        """组装一帧。tools 是全部工具的 ToolStatus，过滤运行中的在这里做。"""
        # 只推送「正在运行」的工具：未安装/未启动的不占行（见 CONTEXT.md 总览页）
        visible = [t for t in tools if t.status != "offline"]
        if any(t.status == "working" for t in visible):
            self._last_activity = now

        brightness = brightness_for(dt.hour)
        page = pick_page(now, bool(visible), now - self._last_activity, brightness)
        if chat:
            # 对话字幕页（A6）：语音对话进行中时凌驾于常规页面之上
            page = "chat"

        return {
            "type": "state",
            "page": page,
            "time": dt.strftime("%H:%M"),
            "date": f"{dt.year}年{dt.month}月{dt.day}日 {WEEKDAYS[dt.weekday()]}",
            "date_ascii": f"{dt.month:02d}-{dt.day:02d} {WEEKDAYS_EN[dt.weekday()]}",
            "tools": [t.to_dict() for t in visible],
            "weather": weather,             # None = 尚未获取到；只在时钟页显示
            "system": system,               # CPU/内存/网速/电池；只在系统页显示
            "alert": self._banner(system),  # 电量横幅；任何页面都要显示
            "chat": chat,                   # 对话字幕；None = 无对话（A6）
            "brightness": brightness,       # 背光 %，真机映射 BLK PWM（A7）
        }
