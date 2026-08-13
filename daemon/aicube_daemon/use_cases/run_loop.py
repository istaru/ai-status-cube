# 用例：采集器主循环（Run Daemon Loop）
# 纯编排与节拍——每 interval 秒：从各端口采集 → 组一帧 → 推送。
# 「从哪采、推给谁、现在几点」全是注入的端口（含 Clock）；「推什么」在
# BuildStateFrame；本用例既不碰 socket，也不 import time/datetime，只按节拍串联。

from .build_state_frame import BuildStateFrame, FrameData
from .interfaces import (ChatSnapshotFeed, Clock, StatePublisher, SystemMonitor,
                    ToolStatusFeed, WeatherProvider)


class RunDaemonLoop:
    def __init__(self, tools: ToolStatusFeed, weather: WeatherProvider,
                 system: SystemMonitor, chat: ChatSnapshotFeed,
                 build_frame: BuildStateFrame, publisher: StatePublisher,
                 clock: Clock, interval: float, speaker_test=None):
        self._tools = tools
        self._weather = weather
        self._system = system
        self._chat = chat
        self._build_frame = build_frame
        self._publisher = publisher
        self._clock = clock
        self._interval = interval
        self._speaker_test = speaker_test

    def tick_once(self) -> dict:
        """采一帧并推送，返回这一帧（便于测试与复用）。"""
        now = self._clock.now()
        frame = self._build_frame(FrameData(
            now=now,
            dt=self._clock.now_dt(),
            tools=self._tools.poll(now),
            weather=self._weather.get(),
            system=self._system.get(),
            chat=self._chat.get(now),
            speaker_test=(self._speaker_test.get(now)
                          if self._speaker_test is not None else None),
        ))
        self._publisher.broadcast(frame)
        return frame

    def run(self):
        next_tick = self._clock.now()
        while True:
            self.tick_once()
            next_tick += self._interval
            self._clock.sleep(max(0.0, next_tick - self._clock.now()))
