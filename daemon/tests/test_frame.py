# 状态帧模块（frame.py）的单元测试——协议帧的回归防线。
# 运行：cd daemon && python3 -m unittest discover -s tests
# 仅用标准库 unittest，守住 daemon 零依赖承诺。

import datetime
import unittest

from aicube_daemon import config
from aicube_daemon.frame import FrameBuilder, FrameData, brightness_for, pick_page
from aicube_daemon.models import ToolStatus

NOON = datetime.datetime(2026, 7, 15, 12, 0)    # 周三白天
NIGHT = datetime.datetime(2026, 7, 15, 1, 30)   # 深夜


def _tool(status="working", **kw):
    return ToolStatus(tool="claude", status=status, model="sonnet-5",
                      context_pct=42, sessions=1, **kw)


def _system(pct=88, plugged=True, charging=False):
    return {"cpu": 10, "mem": 50, "down_kbps": 0, "up_kbps": 0,
            "battery": {"pct": pct, "plugged": plugged, "charging": charging}}


class TestBrightness(unittest.TestCase):
    def test_白天全亮_夜间降档(self):
        self.assertEqual(brightness_for(12), config.BRIGHTNESS_DAY)
        self.assertEqual(brightness_for(22), config.BRIGHTNESS_DAY)
        for hour in (23, 0, 3, 6):
            self.assertEqual(brightness_for(hour), config.BRIGHTNESS_NIGHT)
        self.assertEqual(brightness_for(config.NIGHT_END), config.BRIGHTNESS_DAY)


class TestPickPage(unittest.TestCase):
    def test_工作中总览页_夜间也不进屏保(self):
        self.assertEqual(pick_page(0, True, 0, 100), "overview")
        self.assertEqual(pick_page(0, True, 0, 25), "overview")

    def test_空闲轮换_白天时钟系统_夜间屏保(self):
        idle = config.IDLE_TO_CLOCK + 1
        self.assertIn(pick_page(0, True, idle, 100), ("clock", "system"))
        self.assertEqual(pick_page(0, True, idle, 25), "saver")
        self.assertEqual(pick_page(0, False, 0, 25), "saver")

    def test_屏保开关可关(self):
        old = config.SAVER_AT_NIGHT
        config.SAVER_AT_NIGHT = False
        try:
            self.assertIn(pick_page(0, True, config.IDLE_TO_CLOCK + 1, 25),
                          ("clock", "system"))
        finally:
            config.SAVER_AT_NIGHT = old


class TestBanner(unittest.TestCase):
    def test_低电滞回_回升到阈值以上才消失(self):
        fb = FrameBuilder()
        low = config.BATTERY_LOW
        frame = fb.tick(0, NOON, [], None, _system(pct=low, plugged=False), None)
        self.assertEqual(frame["alert"]["level"], "warn")
        # 回升 1%：仍在滞回区间内，横幅保持
        frame = fb.tick(1, NOON, [], None, _system(pct=low + 1, plugged=False), None)
        self.assertIsNotNone(frame["alert"])
        # 越过消除阈值：横幅消失
        frame = fb.tick(2, NOON, [], None,
                        _system(pct=config.BATTERY_LOW_CLEAR + 1, plugged=False), None)
        self.assertIsNone(frame["alert"])

    def test_插电立即解除低电_充满提示拔线(self):
        fb = FrameBuilder()
        fb.tick(0, NOON, [], None, _system(pct=10, plugged=False), None)
        frame = fb.tick(1, NOON, [], None, _system(pct=10, plugged=True), None)
        self.assertIsNone(frame["alert"])
        frame = fb.tick(2, NOON, [], None, _system(pct=100, plugged=True), None)
        self.assertEqual(frame["alert"]["level"], "ok")

    def test_无电池无横幅(self):
        fb = FrameBuilder()
        frame = fb.tick(0, NOON, [], None, {"cpu": 1, "battery": None}, None)
        self.assertIsNone(frame["alert"])


class TestTick(unittest.TestCase):
    def test_帧字段形状稳定(self):
        # 协议契约：字段集合与关键类型不许悄悄变——固件按这个解析
        frame = FrameBuilder(now=0).tick(0, NOON, [_tool()], None, None, None)
        self.assertEqual(
            sorted(frame),
            ["alert", "brightness", "chat", "date", "date_ascii", "page",
             "system", "time", "tools", "type", "weather"])
        self.assertEqual(frame["type"], "state")
        self.assertEqual(frame["time"], "12:00")
        self.assertEqual(frame["date"], "2026年7月15日 周三")
        self.assertEqual(
            sorted(frame["tools"][0]),
            ["context_pct", "id", "model", "mood", "sessions", "status"])

    def test_离线工具不占行(self):
        frame = FrameBuilder(now=0).tick(
            0, NOON, [_tool(), _tool(status="offline")], None, None, None)
        self.assertEqual(len(frame["tools"]), 1)

    def test_空闲计时_工作刷新_超时切页(self):
        fb = FrameBuilder(now=0)
        self.assertEqual(fb.tick(0, NOON, [_tool()], None, None, None)["page"],
                         "overview")
        # 之后一直空闲：超过 IDLE_TO_CLOCK 进入轮换
        later = config.IDLE_TO_CLOCK + 1
        self.assertIn(fb.tick(later, NOON, [_tool(status="idle")],
                              None, None, None)["page"], ("clock", "system"))
        # 恢复工作：立即回总览页
        self.assertEqual(fb.tick(later + 1, NOON, [_tool()],
                                 None, None, None)["page"], "overview")

    def test_对话字幕页凌驾一切(self):
        chat = {"state": "speaking", "lines": []}
        frame = FrameBuilder(now=0).tick(0, NIGHT, [], None, None, chat)
        self.assertEqual(frame["page"], "chat")
        self.assertEqual(frame["chat"], chat)

    def test_夜间帧_亮度与屏保联动(self):
        frame = FrameBuilder(now=0).tick(0, NIGHT, [], None, None, None)
        self.assertEqual(frame["brightness"], config.BRIGHTNESS_NIGHT)
        self.assertEqual(frame["page"], "saver")

    def test_FrameData关键字构造_与main保持一致(self):
        # main.py 用 FrameData(weather=..., system=..., chat=...) 这条路径组帧；
        # 之前 weather/system/chat 漏写类型注解导致 dataclass 不把它们收进
        # __init__，main.py 一启动就 TypeError 崩溃循环。这里锁死这条真实路径。
        data = FrameData(now=0, dt=NOON, tools=[_tool()],
                          weather={"city": "上海"}, system=_system(), chat=None)
        frame = FrameBuilder(now=0)(data)
        self.assertEqual(frame["weather"], {"city": "上海"})


if __name__ == "__main__":
    unittest.main()
