# 用例：发布固件（Publish Firmware）
# 把一份编译产物显式登记为「可供摆件升级」。编排很薄——真正的拷贝/算 SHA/
# 写 manifest 在第③层 repositories 的 FirmwareStore 里，本用例只认端口。见 ADR-0005。

from .interfaces import FirmwareStore


class PublishFirmware:
    def __init__(self, store: FirmwareStore):
        self._store = store

    def __call__(self, source=None) -> dict:
        return self._store.publish(source)
