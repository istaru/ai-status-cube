# 驱动：TCP 状态推送（TCP Push Server）
# 摆件（或模拟摆件）连上来后，daemon 每帧推一行给所有客户端。实现 StatePublisher
# 端口；帧怎么编码成字节由注入的 encoder 决定（序列化属于适配器职责）。

import socket
import threading

from ...use_cases.interfaces import StatePublisher


class TcpPushServer(StatePublisher):
    """TCP 状态推送。客户端（摆件/模拟摆件）任意多个。"""

    def __init__(self, encode, port, send_timeout=2.0):
        self._encode = encode  # frame(dict) -> bytes（含换行分隔）
        self.port = port
        self._send_timeout = send_timeout  # 秒；超时即视为死连接，摘除
        self._clients = []  # type: list[(socket, peer)]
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
            # 关键防线：给每个客户端设发送超时。否则一个不再收数据的僵尸连接
            # 会让广播卡在 sendall 的 TCP 重传上（可达数十秒到分钟），期间所有
            # 正常摆件都拿不到帧，20s 的指令（喇叭测试等）会整批过期。正常摆件
            # 每秒一帧、帧 ≤8KB，局域网内瞬时发完，超时只可能属于死连接。
            client.settimeout(self._send_timeout)
            print(f"[push] 摆件已连接: {addr[0]}:{addr[1]}")
            with self._lock:
                self._clients.append((client, addr))

    def broadcast(self, frame: dict):
        data = self._encode(frame)
        dead = []
        with self._lock:
            # 只在复制客户端列表时持锁；网络发送不能阻塞连接管理。
            clients = list(self._clients)
        for client, addr in clients:
            try:
                client.sendall(data)
            except OSError:
                # socket.timeout 是 OSError 子类：卡住/已断开的连接一并摘除
                dead.append((client, addr))
        if not dead:
            return
        with self._lock:
            for client, _ in dead:
                for i, (c, a) in enumerate(self._clients):
                    if c is client:
                        del self._clients[i]
                        break
        for client, addr in dead:
            print(f"[push] 摆件已断开: {addr[0]}:{addr[1]}")
            client.close()
