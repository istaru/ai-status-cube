import datetime
import unittest

from aicube_daemon.adapters.collectors.claude import ClaudeCollector
from aicube_daemon.adapters.services.push_service import TcpPushServer
from aicube_daemon.use_cases.run_loop import RunDaemonLoop


class AliveProbe:
    def is_alive(self, name):
        return name == "claude"


class FakeClient:
    def __init__(self, lock, fail=False):
        self._lock = lock
        self.fail = fail
        self.sent = []
        self.lock_was_held = None
        self.closed = False

    def sendall(self, data):
        self.lock_was_held = self._lock.locked()
        if self.fail:
            raise OSError("模拟断开")
        self.sent.append(data)

    def getpeername(self):
        return ("127.0.0.1", 1234)

    def close(self):
        self.closed = True


class FakeClock:
    def __init__(self):
        self.current = 100.0
        self.sleeps = []

    def now(self):
        return self.current

    def now_dt(self):
        return datetime.datetime(2026, 8, 10, 12, 0)

    def sleep(self, seconds):
        self.sleeps.append(seconds)
        self.current += seconds
        if len(self.sleeps) == 2:
            raise StopIteration


class AdvancingBuildFrame:
    def __init__(self, clock):
        self._clock = clock

    def __call__(self, data):
        self._clock.current += 0.25
        return {"type": "state"}


class EmptyToolFeed:
    def poll(self, now):
        return []


class EmptyDataFeed:
    def get(self, *args):
        return None


class NullPublisher:
    def broadcast(self, frame):
        pass


class TestAnimationInputs(unittest.TestCase):
    def test_乱序报错事件不会缩短皱眉保持时间(self):
        collector = ClaudeCollector(
            AliveProbe(), None, 1800.0, 10.0, 80, 75)

        collector.mark_error(100.0, 30.0)
        collector.mark_error(90.0, 30.0)

        self.assertEqual(collector.state.error_until, 130.0)

    def test_新的报错事件可以延长皱眉保持时间(self):
        collector = ClaudeCollector(
            AliveProbe(), None, 1800.0, 10.0, 80, 75)

        collector.mark_error(100.0, 30.0)
        collector.mark_error(110.0, 30.0)

        self.assertEqual(collector.state.error_until, 140.0)

    def test_慢客户端发送时不持有客户端列表锁(self):
        server = TcpPushServer(encode=lambda frame: b"frame", port=0)
        client = FakeClient(server._lock)
        server._clients.append((client, ("127.0.0.1", 1234)))

        server.broadcast({"type": "state"})

        self.assertFalse(client.lock_was_held)
        self.assertEqual(client.sent, [b"frame"])

    def test_断开的客户端从列表移除(self):
        server = TcpPushServer(encode=lambda frame: b"frame", port=0)
        client = FakeClient(server._lock, fail=True)
        server._clients.append((client, ("127.0.0.1", 1234)))

        server.broadcast({"type": "state"})

        self.assertTrue(all(c is not client for c, _ in server._clients))
        self.assertTrue(client.closed)

    def test_主循环按目标时刻睡眠_不叠加采集耗时(self):
        clock = FakeClock()
        loop = RunDaemonLoop(
            EmptyToolFeed(), EmptyDataFeed(), EmptyDataFeed(),
            EmptyDataFeed(), AdvancingBuildFrame(clock), NullPublisher(),
            clock, interval=1.0)

        with self.assertRaises(StopIteration):
            loop.run()

        self.assertEqual(len(clock.sleeps), 2)
        self.assertAlmostEqual(clock.sleeps[0], 0.75)
        self.assertAlmostEqual(clock.sleeps[1], 0.75)


if __name__ == "__main__":
    unittest.main()
