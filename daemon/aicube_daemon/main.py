# 采集器主循环：纯接线与节拍——从哪采（采集器/天气/系统监控）、何时推
# （PUSH_INTERVAL）、推给谁（PushServer）。「推什么」的全部展示决策
# 都在 frame.py 的 FrameBuilder 里（状态帧的唯一权威定义）。
# 运行：python3 -m aicube_daemon  （在 daemon/ 目录下）

import datetime
import time

from . import config
from .chat import ChatService
from .collector_group import CollectorGroup
from .frame import FrameBuilder, FrameData
from .server import PushServer, start_beacon, start_ingest_server
from .sysmon import SysMonService
from .weather import WeatherService


def run():
    collector_group = CollectorGroup.defaults(config.TOOL_SLOTS)

    push = PushServer()
    push.start()
    chat = ChatService()
    start_ingest_server(collector_group, chat)
    start_beacon()
    weather = WeatherService()
    sysmon = SysMonService()
    print(f"[main] 采集器已启动: TCP推送 :{config.TCP_PUSH_PORT} | "
          f"HTTP接收 :{config.HTTP_INGEST_PORT} | UDP广播 :{config.UDP_BEACON_PORT}")

    builder = FrameBuilder(now=time.time())
    while True:
        now = time.time()
        frame = builder(FrameData(
            now=now,
            dt=datetime.datetime.now(),
            tools=collector_group.poll(now),
            weather=weather.get(),
            system=sysmon.get(),
            chat=chat.get(now),
        ))
        push.broadcast(frame)
        time.sleep(config.PUSH_INTERVAL)


if __name__ == "__main__":
    run()
