# 采集器主循环：聚合三个插件的状态，决定总览页/时钟页，每秒推送给摆件
# 运行：python3 -m aicube_daemon  （在 daemon/ 目录下）

import datetime
import time

from . import config
from .collectors.claude import ClaudeCollector
from .collectors.codex import CodexCollector
from .collectors.grok import GrokCollector
from .server import PushServer, start_beacon, start_ingest_server
from .sysmon import SysMonService
from .weather import WeatherService

WEEKDAYS = ["周一", "周二", "周三", "周四", "周五", "周六", "周日"]


def run():
    claude = ClaudeCollector()
    collectors = {c.tool: c for c in [claude, CodexCollector(), GrokCollector()]}

    push = PushServer()
    push.start()
    start_ingest_server(claude)
    start_beacon()
    weather = WeatherService()
    sysmon = SysMonService()
    print(f"[main] 采集器已启动: TCP推送 :{config.TCP_PUSH_PORT} | "
          f"HTTP接收 :{config.HTTP_INGEST_PORT} | UDP广播 :{config.UDP_BEACON_PORT}")

    last_activity = time.time()  # 最后一次有任何工具处于工作中的时刻
    battery_low_latched = False  # 低电横幅的滞回锁存
    while True:
        now = time.time()
        tools = [collectors[t].poll(now) for t in config.TOOL_SLOTS]

        # 只推送「正在运行」的工具：未安装/未启动的不占行（见 CONTEXT.md 总览页）
        visible = [t for t in tools if t.status != "offline"]

        if any(t.status == "working" for t in visible):
            last_activity = now
        idle_for = now - last_activity
        if not visible:
            # 一个 AI 都没在跑：总览页无内容，直接进空闲轮换
            page = "clock" if int(now // config.IDLE_PAGE_ROTATE) % 2 == 0 else "system"
        elif idle_for < config.IDLE_TO_CLOCK:
            page = "overview"
        else:
            # 空闲：时钟页 ⇄ 系统页 每 IDLE_PAGE_ROTATE 秒轮换
            phase = int((idle_for - config.IDLE_TO_CLOCK) // config.IDLE_PAGE_ROTATE)
            page = "clock" if phase % 2 == 0 else "system"

        # 电量横幅：凌驾于页面之上；低电用滞回避免在阈值附近闪烁
        sysdata = sysmon.get()
        alert = None
        bat = (sysdata or {}).get("battery")
        if bat:
            if bat["pct"] <= config.BATTERY_LOW and not bat["plugged"]:
                battery_low_latched = True
            elif bat["plugged"] or bat["pct"] > config.BATTERY_LOW_CLEAR:
                battery_low_latched = False
            if battery_low_latched:
                alert = {"level": "warn", "text": f"电量 {bat['pct']}%，请充电"}
            elif bat["pct"] >= 100 and bat["plugged"]:
                alert = {"level": "ok", "text": "已充满，请拔充电器"}

        dt = datetime.datetime.now()
        push.broadcast({
            "type": "state",
            "page": page,
            "time": dt.strftime("%H:%M"),
            "date": f"{dt.year}年{dt.month}月{dt.day}日 {WEEKDAYS[dt.weekday()]}",
            "tools": [t.to_dict() for t in visible],
            "weather": weather.get(),   # None = 尚未获取到；只在时钟页显示
            "system": sysdata,          # CPU/内存/网速/电池；只在系统页显示
            "alert": alert,             # 电量横幅；任何页面都要显示
        })
        time.sleep(config.PUSH_INTERVAL)


if __name__ == "__main__":
    run()
