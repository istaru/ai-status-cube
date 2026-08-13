# 驱动：固件产物持久化（Disk Firmware Store）
# 磁盘侧的原始 I/O：拷贝产物、算 SHA256、写/读 manifest、供 bin 下载。
# 「算不算发布过」「帧字段长什么样」的业务规则在 entities.firmware_release，
# 由 catalog 适配器调用。决策见 ADR-0005。
#
# 「发布」是显式动作：编译产物待在 firmware/.pio 里不算数，跑一次
#     python3 -m aicube_daemon publish
# 才会拷进 dist/ 并写 manifest。这样 Claude 编译验证不会连带刷你的表。

import hashlib
import json
import shutil
import subprocess
import time
from pathlib import Path

from ...use_cases.interfaces import FirmwareStore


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
            cwd=Path(__file__).resolve().parents[3],
            capture_output=True, text=True, timeout=5)
        if out.returncode == 0 and out.stdout.strip():
            return out.stdout.strip()
    except (OSError, subprocess.SubprocessError):
        pass
    return time.strftime("%Y%m%d-%H%M%S")


class DiskFirmwareStore(FirmwareStore):
    """dist/ 目录下的固件分发。目录与默认产物路径由组合根注入。"""

    def __init__(self, dist_dir, build_path):
        self._dist_dir = Path(dist_dir)
        self._build_path = Path(build_path)

    @property
    def _dir(self) -> Path:
        return self._dist_dir

    def bin_path(self) -> Path:
        return self._dir / "firmware.bin"

    def bin_exists(self) -> bool:
        return self.bin_path().exists()

    def read_bin(self) -> bytes:
        return self.bin_path().read_bytes()

    def read_manifest(self):
        """状态帧每秒都要读，读不到就当没发布过——不抛异常。"""
        path = self._dir / "manifest.json"
        try:
            return json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError, ValueError):
            return None

    def publish(self, source=None) -> dict:
        """把编译产物发布出去。零参数即可：默认取 firmware/.pio 的 firmware.bin。"""
        source = Path(source) if source else self._build_path
        if not source.exists():
            raise SystemExit(
                f"找不到固件产物：{source}\n"
                f"先在 firmware/ 下编译：~/.venvs/platformio/bin/pio run")

        self._dir.mkdir(parents=True, exist_ok=True)
        target = self.bin_path()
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
        (self._dir / "manifest.json").write_text(
            json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
        return manifest
