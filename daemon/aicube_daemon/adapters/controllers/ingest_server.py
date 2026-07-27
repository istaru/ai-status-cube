# 驱动：HTTP 接收端（HTTP Ingest Server）
# 绑 127.0.0.1，只收本机脚本/钩子的入站：
#   POST /statusline  Claude statusLine 钩子
#   POST /event       报错事件打点（A8 表情）
#   POST /chat        对话字幕（A6）
# 只负责 HTTP 收发与路由，业务交给注入的 controller（适配器）；
# controller 返回 True/False，driver 据此映射 HTTP 状态码。

import json
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from ... import config


def start_ingest_server(controller):
    """controller 需提供 statusline/event/chat 三个方法，各返回 bool。"""

    routes = {
        "/statusline": (controller.statusline, 503),
        "/event": (controller.event, 400),
        "/chat": (controller.chat, 400),
    }

    class Handler(BaseHTTPRequestHandler):
        def do_POST(self):
            handler = routes.get(self.path)
            if handler is None:
                self.send_error(404)
                return
            length = int(self.headers.get("Content-Length", 0))
            try:
                payload = json.loads(self.rfile.read(length))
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

    httpd = ThreadingHTTPServer(("127.0.0.1", config.HTTP_INGEST_PORT), Handler)
    threading.Thread(target=httpd.serve_forever,
                     daemon=True, name="http-ingest").start()
