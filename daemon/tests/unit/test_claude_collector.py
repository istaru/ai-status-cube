import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from aicube_daemon.adapters.collectors.claude import ClaudeCollector


class AliveProbe:
    def is_alive(self, name):
        return name == "claude"


class TestClaudeCollector(unittest.TestCase):
    def test_从会话日志读取模型并按文件更新时间判定工作(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            project = root / "project"
            project.mkdir()
            path = project / "session-a.jsonl"
            path.write_text("\n".join([
                json.dumps({"type": "user", "sessionId": "session-a"}),
                json.dumps({
                    "type": "assistant",
                    "sessionId": "session-a",
                    "message": {"model": "claude-sonnet"}
                })
            ]), encoding="utf-8")
            os.utime(path, (100.0, 100.0))

            with patch("aicube_daemon.adapters.collectors.claude.config.CLAUDE_PROJECTS_DIR", root, create=True):
                status = ClaudeCollector(AliveProbe()).poll(105.0)

            self.assertEqual(status.status, "working")
            self.assertEqual(status.model, "claude-sonnet")
            self.assertEqual(status.sessions, 1)
            self.assertEqual(status.context_pct, 0)


if __name__ == "__main__":
    unittest.main()
