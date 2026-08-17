# TCP 推送驱动的死连接隔离用例测试。
# 回归：单个僵尸/卡死连接不得把整轮广播拖到 TCP 重传超时（曾导致全部摆件
# 拿不到帧、20s 指令整批过期——P6 抖动根因，见 push_service 注释）。

import contextlib
import io
import json
import socket
import time
import unittest

from aicube_daemon.adapters.services.push_service import TcpPushServer


def _free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def _encode(frame):
    return (json.dumps(frame, ensure_ascii=False) + "\n").encode("utf-8")


class TcpPushServerTest(unittest.TestCase):
    def setUp(self):
        self.port = _free_port()
        self.server = TcpPushServer(encode=_encode, port=self.port,
                                    send_timeout=0.3)
        self.server.start()

    def _connect(self, rcvbuf=None):
        # 裸 socket + 先设收窗口再 connect，让服务端在握手阶段就得知小窗口，
        # 这样 sendall 必然卡住而不是被窗口外的缓冲吸收。
        client = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        if rcvbuf is not None:
            client.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
        client.settimeout(2)
        client.connect(("127.0.0.1", self.port))
        return client

    def _wait_clients(self, count):
        deadline = time.monotonic() + 2.0
        while time.monotonic() < deadline:
            with self.server._lock:
                if len(self.server._clients) >= count:
                    return
            time.sleep(0.01)
        self.fail(f"等待 {count} 个客户端注册超时")

    def _read_line(self, client):
        data = b""
        while not data.endswith(b"\n"):
            chunk = client.recv(1)
            if not chunk:
                break
            data += chunk
        return data

    def _read_exact(self, client, size):
        data = b""
        while len(data) < size:
            chunk = client.recv(min(65536, size - len(data)))
            if not chunk:
                break
            data += chunk
        return data

    def test_normal_broadcast_delivers_all_clients(self):
        a = self._connect()
        b = self._connect()
        self._wait_clients(2)
        try:
            self.server.broadcast({"type": "state", "page": "saver"})
            for client in (a, b):
                self.assertIn(b'"page": "saver"', self._read_line(client))
        finally:
            a.close()
            b.close()

    def test_stuck_client_does_not_block_healthy_client(self):
        # 僵尸客户端排在最前：收窗口压到最小且从不读，服务端 sendall 必卡。
        stuck = self._connect(rcvbuf=1)
        stuck_local = stuck.getsockname()[1]
        healthy = self._connect()
        self._wait_clients(2)
        try:
            # 帧大小按实测缓冲算：超过「本地发送缓冲 + 对端接收窗口」的总额，
            # 保证对端不读时 sendall 必然阻塞。不写死，避免依赖具体平台默认值。
            probe = socket.socket()
            total_capacity = (stuck.getsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF)
                              + probe.getsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF))
            probe.close()
            pad_size = 2 * total_capacity + 64 * 1024
            big = {"type": "state", "page": "saver", "pad": "x" * pad_size}
            raw = _encode(big)

            out = io.StringIO()
            t0 = time.monotonic()
            with contextlib.redirect_stdout(out):
                self.server.broadcast(big)
            elapsed = time.monotonic() - t0

            # 健康客户端仍收到完整帧；整轮广播被僵尸拖住的时间只限 send_timeout
            self.assertIn(b'"page": "saver"', self._read_exact(healthy, len(raw)))
            self.assertLess(elapsed, 2.0)
            # 僵尸连接被摘除，断连日志带端口（不再是无端口的裸 "已断开"）
            self.assertIn(f"已断开: 127.0.0.1:{stuck_local}", out.getvalue())

            # 再次广播不再卡顿，证明僵尸已从列表摘除
            t0 = time.monotonic()
            self.server.broadcast({"type": "state", "page": "saver"})
            self.assertLess(time.monotonic() - t0, 0.2)
        finally:
            stuck.close()
            healthy.close()


if __name__ == "__main__":
    unittest.main()
