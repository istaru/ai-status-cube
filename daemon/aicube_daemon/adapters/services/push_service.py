# 驱动：TCP 状态推送（TCP Push Server）
# 摆件（或模拟摆件）连上来后，daemon 每帧推一行给所有客户端。实现 StatePublisher
# 端口；帧怎么编码成字节由注入的 encoder 决定（序列化属于适配器职责）。

import socket
import threading

from ... import config
from ...use_cases.interfaces import StatePublisher


class TcpPushServer(StatePublisher):
    """TCP 状态推送。客户端（摆件/模拟摆件）任意多个。"""

    def __init__(self, encode, port: int = config.TCP_PUSH_PORT):
        self._encode = encode  # frame(dict) -> bytes（含换行分隔）
        self.port = port
        self._clients = []  # type: list
        self._lock = threading.Lock()

    def start(self):
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        try:
            srv.bind(("0.0.0.0", self.port))
        except OSError as e:
            if e.errno in (48, 98, 10048):  # macOS / Linux / Windows 的「端口被占」
                raise SystemExit(
                    f"端口 {self.port} 已被占用：采集器多半已经在运行了。\n"
                    f"查找进程：lsof -i :{self.port}（macOS/Linux）"
                    f"或 netstat -ano | findstr {self.port}（Windows）")
            raise
        srv.listen(8)
        threading.Thread(target=self._accept_loop, args=(srv,),
                         daemon=True, name="push-accept").start()

    def _accept_loop(self, srv: socket.socket):
        while True:
            client, addr = srv.accept()
            client.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            print(f"[push] 摆件已连接: {addr[0]}:{addr[1]}")
            with self._lock:
                self._clients.append(client)

    def broadcast(self, frame: dict):
        data = self._encode(frame)
        dead = []
        with self._lock:
            # 只在复制客户端列表时持锁；网络发送不能阻塞连接管理。
            clients = list(self._clients)
        for c in clients:
            try:
                c.sendall(data)
            except OSError:
                dead.append(c)
        if not dead:
            return
        with self._lock:
            for c in dead:
                if c in self._clients:
                    self._clients.remove(c)
        for c in dead:
            try:
                peer = c.getpeername()
                print(f"[push] 摆件已断开: {peer[0]}:{peer[1]}")
            except OSError:
                print("[push] 摆件已断开")
            c.close()
