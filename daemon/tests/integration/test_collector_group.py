import unittest

from aicube_daemon.adapters.collectors.collector_group import CollectorGroup
from aicube_daemon.entities.tool_status import ToolStatus


class FakeCollector:
    def __init__(self, tool):
        self.tool = tool
        self.payloads = []
        self.errors = []

    def poll(self, now):
        return ToolStatus(tool=self.tool, status="idle", model=str(now))

    def ingest(self, payload):
        self.payloads.append(payload)

    def mark_error(self, now, hold):
        self.errors.append((now, hold))


class TestCollectorGroup(unittest.TestCase):
    def test_按槽位顺序轮询_缺失插件输出离线(self):
        codex = FakeCollector("codex")
        group = CollectorGroup([codex], ["claude", "codex"])

        statuses = group.poll(12.0)

        self.assertEqual([item.tool for item in statuses], ["claude", "codex"])
        self.assertEqual(statuses[0].status, "offline")
        self.assertEqual(statuses[1].model, "12.0")

    def test_statusline只投递给Claude插件(self):
        claude = FakeCollector("claude")
        group = CollectorGroup([claude], ["claude"])

        self.assertTrue(group.ingest_statusline({"session_id": "一"}))
        self.assertEqual(claude.payloads, [{"session_id": "一"}])

        missing = CollectorGroup([], ["claude"])
        self.assertFalse(missing.ingest_statusline({"session_id": "二"}))

    def test_错误事件按工具路由_未知工具拒绝(self):
        claude = FakeCollector("claude")
        group = CollectorGroup([claude], ["claude"])

        self.assertTrue(group.mark_error("claude", 10.0, 30.0))
        self.assertEqual(claude.errors, [(10.0, 30.0)])
        self.assertFalse(group.mark_error("missing", 10.0, 30.0))

    def test_重复工具立即拒绝_避免静默覆盖(self):
        with self.assertRaisesRegex(ValueError, "重复"):
            CollectorGroup([FakeCollector("claude"), FakeCollector("claude")],
                           ["claude"])


if __name__ == "__main__":
    unittest.main()
