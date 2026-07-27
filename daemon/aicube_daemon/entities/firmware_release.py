# 领域规则：OTA 固件发布（Firmware Release）
# manifest 是否算「可供升级」、以及塞进状态帧的字段长什么样，这套规则与
# 磁盘无关，是纯业务判断。读盘取 manifest 的动作在外层（catalog 适配器）。
# 判定升不升级只看 sha256（内容寻址），version 仅供显示。见 ADR-0005。


def is_publishable(manifest, bin_exists: bool) -> bool:
    """manifest 有 sha256 且对应的 bin 文件确实在，才算发布过。
    只写 manifest 不放 bin：摆件按它去下载会 404，不如当没发布。"""
    if not manifest or not manifest.get("sha256"):
        return False
    return bin_exists


def to_frame_field(manifest, device_port: int) -> dict:
    """状态帧里的 firmware 字段。不带完整 URL，只带端口——摆件用它已经连着的
    daemon IP 自己拼，比 daemon 猜自己的局域网 IP 可靠（多网卡机器上会猜错）。"""
    return {
        "sha256": manifest["sha256"],
        "size": manifest["size"],
        "version": manifest["version"],
        "port": device_port,
        "path": "/firmware.bin",
    }
