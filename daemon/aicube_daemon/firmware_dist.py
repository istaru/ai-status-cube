# OTA 固件分发：发布产物、算 SHA256、供摆件下载、收摆件的版本上报。
# 决策见 docs/adr/0005-OTA在线升级.md。
#
# 「发布」是显式动作：编译产物待在 firmware/.pio 里不算数，跑一次
#     python3 -m aicube_daemon publish
# 才会拷进 dist/ 并写 manifest。这样 Claude 编译验证不会连带刷你的表。
#
# 供给端口独立于 HTTP_INGEST_PORT：后者绑 127.0.0.1 只收本机的 statusline 钩子，
# 不该为了 OTA 把它暴露到局域网。这里另开一个绑 0.0.0.0 的设备端口。

import hashlib
import json
import shutil
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from . import config


def _sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _version_string() -> str:
    """人类可读版本，仅供显示与日志——判定升级与否只看 SHA256。
    打了 tag 之后 git describe 自然变成 v1.2.3，协议不用改。"""
    try:
        out = subprocess.run(
            ["git", "describe", "--tags", "--always", "--dirty"],
            cwd=Path(__file__).resolve().parents[2],
            capture_output=True, text=True, timeout=5)
        if out.returncode == 0 and out.stdout.strip():
            return out.stdout.strip()
    except (OSError, subprocess.SubprocessError):
        pass
    return time.strftime("%Y%m%d-%H%M%S")


def publish(source: Path = None) -> dict:
    """把编译产物发布出去。零参数即可：默认取 firmware/.pio 的 firmware.bin。"""
    source = Path(source) if source else config.FIRMWARE_BUILD_PATH
    if not source.exists():
        raise SystemExit(
            f"找不到固件产物：{source}\n"
            f"先在 firmware/ 下编译：~/.venvs/platformio/bin/pio run")

    config.FIRMWARE_DIST_DIR.mkdir(parents=True, exist_ok=True)
    target = config.FIRMWARE_DIST_DIR / "firmware.bin"
    # 先拷到临时文件再改名：摆件可能正在下载，避免读到写了一半的文件
    staging = target.with_suffix(".bin.part")
    shutil.copy2(source, staging)
    staging.replace(target)

    manifest = {
        "sha256": _sha256(target),
        "size": target.stat().st_size,
        "version": _version_string(),
        "published_at": time.strftime("%Y-%m-%d %H:%M:%S"),
    }
    (config.FIRMWARE_DIST_DIR / "manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    return manifest


def load_manifest():
    """状态帧每秒都要读，读不到就当没发布过——不抛异常。"""
    path = config.FIRMWARE_DIST_DIR / "manifest.json"
    try:
        manifest = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError, ValueError):
        return None
    if not manifest.get("sha256"):
        return None
    if not (config.FIRMWARE_DIST_DIR / "firmware.bin").exists():
        return None
    return manifest


def frame_field():
    """状态帧里的 firmware 字段。不带完整 URL，只带端口——摆件用它已经连着的
    daemon IP 自己拼，比 daemon 猜自己的局域网 IP 可靠（多网卡机器上会猜错）。"""
    manifest = load_manifest()
    if not manifest:
        return None
    return {
        "sha256": manifest["sha256"],
        "size": manifest["size"],
        "version": manifest["version"],
        "port": config.HTTP_DEVICE_PORT,
        "path": "/firmware.bin",
    }


def start_device_server():
    """绑 0.0.0.0：摆件要够得着。只有两个端点，都不接受任意路径。"""

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path != "/firmware.bin":
                self.send_error(404)
                return
            binary = config.FIRMWARE_DIST_DIR / "firmware.bin"
            if not binary.exists():
                self.send_error(404)
                return
            data = binary.read_bytes()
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
            _print_device_report(payload, self.client_address[0])
            self.send_response(204)
            self.end_headers()

        def log_message(self, *args):
            pass  # 固件下载会刷屏，报告我们自己打

    httpd = ThreadingHTTPServer(("0.0.0.0", config.HTTP_DEVICE_PORT), Handler)
    threading.Thread(target=httpd.serve_forever,
                     daemon=True, name="http-device").start()


def _print_device_report(payload: dict, peer: str):
    """摆件开机上报。现有 TCP 是单向的（daemon → 摆件），没有这条上行
    就无法知道升级到底成没成、或者是不是悄悄回滚了。"""
    sha = (payload.get("sha256") or "")[:12] or "?"
    version = payload.get("version") or "?"
    if payload.get("rolled_back"):
        print(f"[ota] 摆件 {peer} 回滚了：新固件没通过健康检查，"
              f"当前停在 {version} ({sha})")
    elif payload.get("just_upgraded"):
        print(f"[ota] 摆件 {peer} 已升级到 {version} ({sha})")
    else:
        print(f"[ota] 摆件 {peer} 上线，当前 {version} ({sha})")
    if payload.get("blacklisted"):
        print(f"[ota] 摆件 {peer} 已拉黑固件 {payload['blacklisted'][:12]}，"
              f"发布新一版即可恢复升级")
