# 状态帧模块（frame.py）的单元测试——协议帧的回归防线。
# 运行：cd daemon && python3 -m unittest discover -s tests/unit
# （包内无 __init__.py，从 tests 顶层 discover 递归不进子目录，需分别指定）
# 仅用标准库 unittest，守住 daemon 零依赖承诺。

import datetime
import json
import tempfile
import unittest
from pathlib import Path

from aicube_daemon import config
from aicube_daemon.adapters.repositories.firmware_catalog import DiskFirmwareCatalog
from aicube_daemon.adapters.repositories.firmware_store import DiskFirmwareStore
from aicube_daemon.entities.display_rules import brightness_for, pick_page
from aicube_daemon.entities.tool_status import ToolStatus
from aicube_daemon.use_cases.build_state_frame import (BuildStateFrame, FrameData,
                                                       FrameSettings)

NOON = datetime.datetime(2026, 7, 15, 12, 0)    # 周三白天
NIGHT = datetime.datetime(2026, 7, 15, 1, 30)   # 深夜


def _settings() -> FrameSettings:
    """用 config 的默认阈值构造，与线上组合根注入的一致。"""
    return FrameSettings(
        night_start=config.NIGHT_START, night_end=config.NIGHT_END,
        brightness_day=config.BRIGHTNESS_DAY, brightness_night=config.BRIGHTNESS_NIGHT,
        battery_low=config.BATTERY_LOW, battery_low_clear=config.BATTERY_LOW_CLEAR)


def make_builder(now: float = 0.0) -> BuildStateFrame:
    """组帧用例 + 磁盘固件目录（读 config.FIRMWARE_DIST_DIR，测试可临时替换）。
    now 形参仅为兼容旧调用点，用例本身已不吃时钟。"""
    return BuildStateFrame(DiskFirmwareCatalog(DiskFirmwareStore(
        config.FIRMWARE_DIST_DIR, config.FIRMWARE_BUILD_PATH),
        config.HTTP_DEVICE_PORT), _settings())


def _brightness(hour: int) -> int:
    """按 config 阈值调纯函数 brightness_for（实体不再 import config）。"""
    return brightness_for(hour, config.NIGHT_START, config.NIGHT_END,
                          config.BRIGHTNESS_DAY, config.BRIGHTNESS_NIGHT)


def _tool(status="working", **kw):
    return ToolStatus(tool="claude", status=status, model="sonnet-5",
                      context_pct=42, sessions=1, **kw)


def _system(pct=88, plugged=True, charging=False):
    return {"cpu": 10, "mem": 50, "down_kbps": 0, "up_kbps": 0,
            "battery": {"pct": pct, "plugged": plugged, "charging": charging}}


class TestBrightness(unittest.TestCase):
    def test_白天全亮_夜间降档(self):
        self.assertEqual(_brightness(12), config.BRIGHTNESS_DAY)
        self.assertEqual(_brightness(22), config.BRIGHTNESS_DAY)
        for hour in (23, 0, 3, 6):
            self.assertEqual(_brightness(hour), config.BRIGHTNESS_NIGHT)
        self.assertEqual(_brightness(config.NIGHT_END), config.BRIGHTNESS_DAY)


class TestPickPage(unittest.TestCase):
    def test_有AI无论工作或空闲都显示总览(self):
        self.assertEqual(pick_page(True), "overview")

    def test_没有AI无论昼夜都显示屏保(self):
        self.assertEqual(pick_page(False), "saver")


class TestBanner(unittest.TestCase):
    def test_低电滞回_回升到阈值以上才消失(self):
        fb = make_builder()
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
        fb = make_builder()
        fb.tick(0, NOON, [], None, _system(pct=10, plugged=False), None)
        frame = fb.tick(1, NOON, [], None, _system(pct=10, plugged=True), None)
        self.assertIsNone(frame["alert"])
        frame = fb.tick(2, NOON, [], None, _system(pct=100, plugged=True), None)
        self.assertEqual(frame["alert"]["level"], "ok")

    def test_无电池无横幅(self):
        fb = make_builder()
        frame = fb.tick(0, NOON, [], None, {"cpu": 1, "battery": None}, None)
        self.assertIsNone(frame["alert"])


class TestFirmwareField(unittest.TestCase):
    """OTA 字段（ADR-0005）。frame.py 每帧读一次磁盘上的 manifest，这是个
    隐藏依赖——不隔离的话这几个断言会随「本机发布过没有」飘。"""

    def setUp(self):
        self._real_dir = config.FIRMWARE_DIST_DIR
        self._tmp = tempfile.TemporaryDirectory()
        config.FIRMWARE_DIST_DIR = Path(self._tmp.name)

    def tearDown(self):
        config.FIRMWARE_DIST_DIR = self._real_dir
        self._tmp.cleanup()

    def _frame(self):
        return make_builder(now=0).tick(0, NOON, [_tool()], None, None, None)

    def test_没发布过时为None(self):
        self.assertIsNone(self._frame()["firmware"])

    def test_有manifest但没bin也算没发布(self):
        # 只写 manifest 不放 bin：摆件按它去下载会 404，不如当没发布
        (config.FIRMWARE_DIST_DIR / "manifest.json").write_text(
            json.dumps({"sha256": "a" * 64, "size": 1, "version": "v0"}))
        self.assertIsNone(self._frame()["firmware"])

    def test_发布后带出判定所需字段(self):
        (config.FIRMWARE_DIST_DIR / "firmware.bin").write_bytes(b"x")
        (config.FIRMWARE_DIST_DIR / "manifest.json").write_text(
            json.dumps({"sha256": "a" * 64, "size": 1, "version": "v0.1.0"}))
        field = self._frame()["firmware"]
        # 不带完整 URL：摆件用自己连着的 daemon IP 拼，daemon 猜自己的局域网
        # IP 在多网卡机器上会猜错
        self.assertEqual(sorted(field),
                         ["path", "port", "sha256", "size", "version"])
        self.assertEqual(field["sha256"], "a" * 64)
        self.assertEqual(field["port"], config.HTTP_DEVICE_PORT)
        self.assertNotIn("url", field)


class TestTick(unittest.TestCase):
    def test_帧字段形状稳定(self):
        # 协议契约：字段集合与关键类型不许悄悄变——固件按这个解析
        frame = make_builder(now=0).tick(0, NOON, [_tool()], None, None, None)
        self.assertEqual(
            sorted(frame),
            ["alert", "brightness", "chat", "date", "date_ascii", "date_full",
             "firmware", "page", "speaker_test", "system", "time", "time_full",
             "tools", "type", "weather"])
        self.assertEqual(frame["type"], "state")
        self.assertEqual(frame["time"], "12:00")
        self.assertEqual(frame["date"], "2026年7月15日 周三")
        # 页脚字段：固件拼成 "2026-07-15 周三 · 12:00:00"
        self.assertEqual(frame["date_full"], "2026-07-15 周三")
        self.assertEqual(frame["time_full"], "12:00:00")
        # 旧字段不许被新格式带跑：屏保小字时间与开机彩蛋仍依赖它们
        self.assertEqual(frame["date_ascii"], "07-15 WED")
        self.assertIsNone(frame["speaker_test"])
        self.assertEqual(
            sorted(frame["tools"][0]),
            ["context_pct", "id", "model", "mood", "sessions", "status"])

    def test_离线工具不占行(self):
        frame = make_builder(now=0).tick(
            0, NOON, [_tool(), _tool(status="offline")], None, None, None)
        self.assertEqual(len(frame["tools"]), 1)

    def test_AI工具空闲时仍保持总览页(self):
        fb = make_builder(now=0)
        self.assertEqual(fb.tick(0, NOON, [_tool()], None, None, None)["page"],
                         "overview")
        self.assertEqual(fb.tick(9999, NIGHT, [_tool(status="idle")],
                                 None, None, None)["page"], "overview")

    def test_没有AI和对话时屏保是默认页(self):
        frame = make_builder(now=0).tick(0, NOON, [], None, None, None)
        self.assertEqual(frame["page"], "saver")

    def test_对话字幕页凌驾一切(self):
        chat = {"state": "speaking", "lines": []}
        frame = make_builder(now=0).tick(0, NIGHT, [], None, None, chat)
        self.assertEqual(frame["page"], "chat")
        self.assertEqual(frame["chat"], chat)

    def test_夜间帧_亮度与屏保联动(self):
        frame = make_builder(now=0).tick(0, NIGHT, [], None, None, None)
        self.assertEqual(frame["brightness"], config.BRIGHTNESS_NIGHT)
        self.assertEqual(frame["page"], "saver")

    def test_FrameData关键字构造_与main保持一致(self):
        # main.py 用 FrameData(weather=..., system=..., chat=...) 这条路径组帧；
        # 之前 weather/system/chat 漏写类型注解导致 dataclass 不把它们收进
        # __init__，main.py 一启动就 TypeError 崩溃循环。这里锁死这条真实路径。
        data = FrameData(now=0, dt=NOON, tools=[_tool()],
                          weather={"city": "上海"}, system=_system(), chat=None)
        frame = make_builder(now=0)(data)
        self.assertEqual(frame["weather"], {"city": "上海"})


if __name__ == "__main__":
    unittest.main()
