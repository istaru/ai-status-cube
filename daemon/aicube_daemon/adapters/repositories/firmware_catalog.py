# 适配器：固件目录（Disk Firmware Catalog）
# 实现 FirmwareCatalog 端口。读盘取 manifest（经 store），再用第①层
# entities.firmware_release 的规则判定「算不算发布过」「帧字段长什么样」。

from ...entities import firmware_release
from ...use_cases.interfaces import FirmwareCatalog


class DiskFirmwareCatalog(FirmwareCatalog):
    def __init__(self, store, device_port):
        self._store = store
        self._device_port = device_port

    def load_manifest(self):
        """已发布则返回 manifest，否则 None（供启动日志显示用）。"""
        manifest = self._store.read_manifest()
        if not firmware_release.is_publishable(manifest, self._store.bin_exists()):
            return None
        return manifest

    def frame_field(self):
        manifest = self.load_manifest()
        if not manifest:
            return None
        return firmware_release.to_frame_field(manifest, self._device_port)
