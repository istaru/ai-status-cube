import unittest

from aicube_daemon.entities.collector_state import CollectorState
from aicube_daemon.entities.tool_status import SessionInfo


class TestCollectorState(unittest.TestCase):
    def _state(self, context_pct=62):
        state = CollectorState(tool="codex")
        state.sessions["session-a"] = SessionInfo(
            session_id="session-a", last_update=100.0,
            model="gpt-5", context_pct=context_pct)
        return state

    def test_上下文达到阈值后冒汗(self):
        status = self._state(80).aggregate(
            100.0, working_window=10.0, expire=1800.0,
            process_alive=True, sweat_pct=80, sweat_clear_pct=75)

        self.assertEqual(status.mood, "sweat")

    def test_阈值附近回落时保持冒汗_降到清除阈值才恢复(self):
        state = self._state(80)
        kwargs = dict(
            working_window=10.0, expire=1800.0,
            process_alive=True, sweat_pct=80, sweat_clear_pct=75)

        self.assertEqual(state.aggregate(100.0, **kwargs).mood, "sweat")
        state.sessions["session-a"].context_pct = 79
        self.assertEqual(state.aggregate(101.0, **kwargs).mood, "sweat")
        state.sessions["session-a"].context_pct = 75
        self.assertEqual(state.aggregate(102.0, **kwargs).mood, "work")


if __name__ == "__main__":
    unittest.main()
