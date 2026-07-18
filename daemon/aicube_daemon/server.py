# 网络层：三个通道，全部标准库实现
#   1. TCP 推送：摆件连上来后，daemon 每秒推一行状态 JSON（换行分隔）
#   2. HTTP 接收：Claude statusLine 钩子 POST /statusline；
#      报错事件打点 POST /event（A8 表情）；对话字幕 POST /chat（A6）——
#      两者任何脚本/钩子都能 curl
#   3. UDP 发现广播：每 2 秒向局域网广播 "AICUBE1 tcp=<port>"，摆件据此找到 daemon

import json
import socket
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from . import config


class PushServer:
    """TCP 状态推送。客户端（摆件/模拟摆件）任意多个。"""

    def __init__(self, port: int = config.TCP_PUSH_PORT):
        self.port = port
        self._clients: list[socket.socket] = []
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

    def broadcast(self, state: dict):
        data = (json.dumps(state, ensure_ascii=False) + "\n").encode("utf-8")
        dead = []
        with self._lock:
            for c in self._clients:
                try:
                    c.sendall(data)
                except OSError:
                    dead.append(c)
            for c in dead:
                self._clients.remove(c)
                try:
                    peer = c.getpeername()
                    print(f"[push] 摆件已断开: {peer[0]}:{peer[1]}")
                except OSError:
                    print("[push] 摆件已断开")
                c.close()


def start_ingest_server(collector_group, chat=None):
    """HTTP 接收：Claude statusLine 钩子（/statusline）、报错事件打点（/event）、
    对话字幕（/chat）"""

    class Handler(BaseHTTPRequestHandler):
        def do_POST(self):
            length = int(self.headers.get("Content-Length", 0))
            try:
                payload = json.loads(self.rfile.read(length))
            except (json.JSONDecodeError, ValueError):
                self.send_error(400)
                return
            if self.path == "/statusline":
                if not collector_group.ingest_statusline(payload):
                    self.send_error(503)
                    return
            elif self.path == "/event":
                # {"tool": "claude", "event": "error"} → 该工具皱眉 ERROR_FACE_HOLD 秒
                if payload.get("event") != "error" or not collector_group.mark_error(
                        payload.get("tool"), time.time(), config.ERROR_FACE_HOLD):
                    self.send_error(400)
                    return
            elif self.path == "/chat":
                # {"state": "listening|thinking|speaking", "role": "user|assistant",
                #  "text": "..."} → 摆件切到字幕页并滚动显示
                if not chat or not chat.ingest(payload):
                    self.send_error(400)
                    return
            else:
                self.send_error(404)
                return
            self.send_response(204)
            self.end_headers()

        def log_message(self, *args):
            pass  # statusline 刷新频繁，不刷屏

    httpd = ThreadingHTTPServer(("127.0.0.1", config.HTTP_INGEST_PORT), Handler)
    threading.Thread(target=httpd.serve_forever,
                     daemon=True, name="http-ingest").start()


def start_beacon():
    """UDP 发现广播"""
    msg = f"{config.UDP_BEACON_MAGIC} tcp={config.TCP_PUSH_PORT}".encode()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)

    def loop():
        import time
        while True:
            try:
                sock.sendto(msg, ("255.255.255.255", config.UDP_BEACON_PORT))
            except OSError:
                pass
            time.sleep(config.UDP_BEACON_INTERVAL)

    threading.Thread(target=loop, daemon=True, name="udp-beacon").start()
