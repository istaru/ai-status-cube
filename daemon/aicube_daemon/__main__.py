# 入口：无参数跑采集器主循环；publish 发布一版固件给摆件 OTA。
#   python3 -m aicube_daemon              # 跑采集器
#   python3 -m aicube_daemon publish      # 发布当前编译产物（零参数）
#   python3 -m aicube_daemon publish <路径>  # 发布指定 .bin

import sys

from .adapters.repositories.firmware_store import DiskFirmwareStore
from . import config
from .frameworks.dependencies import run

if len(sys.argv) > 1 and sys.argv[1] == "publish":
    source = sys.argv[2] if len(sys.argv) > 2 else None
    store = DiskFirmwareStore(config.FIRMWARE_DIST_DIR,
                              config.FIRMWARE_BUILD_PATH)
    info = store.publish(source)
    print(f"[ota] 已发布 {info['version']}")
    print(f"      SHA256 {info['sha256']}")
    print(f"      大小   {info['size'] / 1024:.0f}KB")
    print("      采集器正在运行的话，摆件下一帧就会看到并开始升级")
elif len(sys.argv) > 1:
    raise SystemExit(f"未知命令：{sys.argv[1]}（可用：publish）")
else:
    run()
