# 驱动：跨平台进程列表（Process List）
# macOS / Linux 用 ps，Windows 用 tasklist，均为系统自带命令。
# 只负责「拉一份进程清单」与「清单里有没有某个进程」两件原始 I/O，
# 缓存与 is_alive 语义在适配器层（CachedProcessProbe）。

import subprocess
import sys


class ProcessList:
    def snapshot(self) -> str:
        """当前进程清单（小写）。拉取失败返回空串。"""
        try:
            if sys.platform == "win32":
                out = subprocess.run(
                    ["tasklist", "/FO", "CSV", "/NH"],
                    capture_output=True, text=True, timeout=5,
                ).stdout
            else:
                out = subprocess.run(
                    ["ps", "-axo", "comm="],
                    capture_output=True, text=True, timeout=5,
                ).stdout
        except Exception:
            return ""
        return out.lower()

    def contains(self, listing: str, name: str) -> bool:
        """进程名（不含路径）出现在清单中即视为运行中"""
        needle = name.lower()
        if sys.platform == "win32":
            return f'"{needle}.exe"' in listing or f'"{needle}"' in listing
        return any(line.rsplit("/", 1)[-1] == needle
                   for line in listing.splitlines())
