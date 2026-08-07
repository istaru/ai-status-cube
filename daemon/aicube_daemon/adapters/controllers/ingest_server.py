# 驱动：HTTP 接收端（HTTP Ingest Server）
# 监听局域网：/audio 接收摆件 PCM；其他入站仍只接受本机脚本/钩子：
#   POST /statusline  Claude statusLine 钩子
#   POST /event       报错事件打点（A8 表情）
#   POST /chat        对话字幕（A6）
#   POST /audio       16kHz/16bit/单声道 PCM（V2'）
# 只负责 HTTP 收发与路由，业务交给注入的 controller（适配器）；
# controller 返回 True/False，driver 据此映射 HTTP 状态码。

import json
import ipaddress
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from ... import config


def _read_exact(stream, length):
    chunks = []
    remaining = length
    while remaining:
        chunk = stream.read(remaining)
        if not chunk:
            raise ValueError("请求体提前结束")
        chunks.append(chunk)
        remaining -= len(chunk)
    return b"".join(chunks)


def _read_chunked(stream, max_bytes):
    chunks = []
    total = 0
    while True:
        line = stream.readline(8192)
        if not line:
            raise ValueError("chunked 请求体提前结束")
        try:
            size = int(line.split(b";", 1)[0].strip(), 16)
        except ValueError as exc:
            raise ValueError("chunk 大小无效") from exc
        if size < 0:
            # int("-1", 16) 能解析成功，但负数会让 total 变负、绕开 max_bytes 上限
            raise ValueError("chunk 大小无效")
        if size == 0:
            while stream.readline(8192) not in (b"\r\n", b"\n", b""):
                pass
            return b"".join(chunks)
        total += size
        if total > max_bytes:
            raise ValueError("请求体超过允许大小")
        chunks.append(_read_exact(stream, size))
        if _read_exact(stream, 2) != b"\r\n":
            raise ValueError("chunk 缺少结束符")


def _read_body(handler, max_bytes=None):
    transfer_encoding = handler.headers.get("Transfer-Encoding", "").lower()
    if "chunked" in transfer_encoding:
        if max_bytes is None:
            max_bytes = 1024 * 1024
        return _read_chunked(handler.rfile, max_bytes)
    try:
        length = int(handler.headers.get("Content-Length", "0"))
    except ValueError as exc:
        raise ValueError("Content-Length 无效") from exc
    if length < 0 or max_bytes is not None and length > max_bytes:
        raise ValueError("请求体超过允许大小")
    return _read_exact(handler.rfile, length)


def start_ingest_server(controller, host=None, port=None):
    """controller 需提供 statusline/event/chat/audio 方法；返回 HTTP 服务实例。"""

    routes = {
        "/statusline": (controller.statusline, 503),
        "/event": (controller.event, 400),
        "/chat": (controller.chat, 400),
    }

    class Handler(BaseHTTPRequestHandler):
        def do_POST(self):
            if self.path != "/audio" and not _is_loopback(self.client_address[0]):
                self.send_error(403)
                return
            if self.path == "/audio":
                try:
                    body = _read_body(self, config.AUDIO_MAX_BYTES)
                    receipt = controller.audio(body, dict(self.headers.items()))
                except ValueError as exc:
                    # send_error 的响应行只认 latin-1，中文原因要写进服务端日志，不能塞给客户端
                    print(f"[audio] 请求被拒绝: {exc}")
                    self.send_error(400)
                    return
                if receipt is None:
                    self.send_error(503)
                    return
                payload = json.dumps(receipt.to_dict(), ensure_ascii=False).encode("utf-8")
                self.send_response(201)
                self.send_header("Content-Type", "application/json; charset=utf-8")
                self.send_header("Content-Length", str(len(payload)))
                self.end_headers()
                self.wfile.write(payload)
                return

            handler = routes.get(self.path)
            if handler is None:
                self.send_error(404)
                return
            try:
                payload = json.loads(_read_body(self))
            except (json.JSONDecodeError, ValueError):
                self.send_error(400)
                return
            action, fail_code = handler
            if not action(payload):
                self.send_error(fail_code)
                return
            self.send_response(204)
            self.end_headers()

        def log_message(self, *args):
            pass  # statusline 刷新频繁，不刷屏

    httpd = ThreadingHTTPServer((host or config.HTTP_INGEST_BIND,
                                 config.HTTP_INGEST_PORT if port is None else port),
                                Handler)
    threading.Thread(target=httpd.serve_forever,
                     daemon=True, name="http-ingest").start()
    return httpd


def _is_loopback(address):
    try:
        return ipaddress.ip_address(address).is_loopback
    except ValueError:
        return False
