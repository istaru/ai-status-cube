# 跨平台进程检测：判断某个 CLI 工具是否在运行
# macOS / Linux 用 ps，Windows 用 tasklist，均为系统自带命令。

import subprocess
import sys
import time

_CACHE: dict[str, tuple[float, str]] = {}
_CACHE_TTL = 3.0  # 进程列表拉取不便宜，3 秒内复用结果


def _list_processes() -> str:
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
    return out.lower()


def process_alive(name: str) -> bool:
    """进程名（不含路径）出现在进程列表中即视为运行中"""
    now = time.time()
    cached = _CACHE.get("__list__")
    if cached and now - cached[0] < _CACHE_TTL:
        listing = cached[1]
    else:
        try:
            listing = _list_processes()
        except Exception:
            listing = ""
        _CACHE["__list__"] = (now, listing)
    needle = name.lower()
    if sys.platform == "win32":
        return f'"{needle}.exe"' in listing or f'"{needle}"' in listing
    return any(line.rsplit("/", 1)[-1] == needle
               for line in listing.splitlines())
