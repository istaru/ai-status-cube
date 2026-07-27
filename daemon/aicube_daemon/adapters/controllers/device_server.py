# 驱动：OTA 设备端口（Device HTTP Server）
# 绑 0.0.0.0（摆件要够得着），只两个端点：
#   GET  /firmware.bin  下载固件（经 store 读盘）
#   POST /device        摆件开机/升级结果上报（交给注入的 report 回调）
# 供给端口独立于 HTTP_INGEST_PORT：后者绑 127.0.0.1 只收本机 statusline 钩子，
# 不该为了 OTA 把它暴露到局域网。见 ADR-0005。

import json
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from ... import config


def start_device_server(store, report):
    """store 提供 bin_exists()/read_bin()；report(payload, peer) 处理上报。"""

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path != "/firmware.bin":
                self.send_error(404)
                return
            if not store.bin_exists():
                self.send_error(404)
                return
            data = store.read_bin()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_POST(self):
            if self.path != "/device":
                self.send_error(404)
                return
            length = int(self.headers.get("Content-Length", 0))
            try:
                payload = json.loads(self.rfile.read(length))
            except (json.JSONDecodeError, ValueError):
                self.send_error(400)
                return
            report(payload, self.client_address[0])
            self.send_response(204)
            self.end_headers()

        def log_message(self, *args):
            pass  # 固件下载会刷屏，报告我们自己打

    httpd = ThreadingHTTPServer(("0.0.0.0", config.HTTP_DEVICE_PORT), Handler)
    threading.Thread(target=httpd.serve_forever,
                     daemon=True, name="http-device").start()
