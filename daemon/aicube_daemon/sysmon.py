# 系统监控模块：CPU / 内存 / 实时网速 / 电池
# 纯标准库，三平台分别走系统自带命令。
# 采样方法作为 SysMonService 的实例方法，模块级全局状态已消除：
# _prev_cpu 从 module-level global 移到实例字段。

import re
import subprocess
import sys
import threading
import time
from pathlib import Path

REFRESH = 2.0


def _run(cmd) -> str:
    try:
        return subprocess.run(cmd, capture_output=True, text=True,
                              timeout=8).stdout
    except Exception:
        return ""


class SysMonService:

    def __init__(self):
        self._lock = threading.Lock()
        self._data = None
        self._prev_cpu = None  # Linux CPU: /proc/stat 两次采样求差
        threading.Thread(target=self._loop, daemon=True, name="sysmon").start()

    def get(self):
        with self._lock:
            return self._data

    # ---------- CPU ----------
    def _cpu_pct(self) -> int:
        if sys.platform == "darwin":
            out = _run(["top", "-l", "1", "-n", "0"])
            m = re.search(r"CPU usage:\s*([\d.]+)% user,\s*([\d.]+)% sys", out)
            return round(float(m.group(1)) + float(m.group(2))) if m else 0
        if sys.platform.startswith("linux"):
            parts = Path("/proc/stat").read_text().splitlines()[0].split()[1:8]
            nums = [int(x) for x in parts]
            idle, total = nums[3] + nums[4], sum(nums)
            if self._prev_cpu is None:
                self._prev_cpu = (idle, total)
                return 0
            pidle, ptotal = self._prev_cpu
            didle, dtotal = idle - pidle, total - ptotal
            self._prev_cpu = (idle, total)
            return round(100 * (1 - didle / dtotal)) if dtotal else 0
        if sys.platform == "win32":
            out = _run(["typeperf", r"\Processor(_Total)\% Processor Time", "-sc", "1"])
            nums = re.findall(r'"([\d.]+)"', out)
            return round(float(nums[-1])) if nums else 0
        return 0

    # ---------- 内存 ----------
    def _mem_pct(self) -> int:
        if sys.platform == "darwin":
            total = int(_run(["sysctl", "-n", "hw.memsize"]) or 0)
            out = _run(["vm_stat"])
            page = 4096
            m = re.search(r"page size of (\d+)", out)
            if m:
                page = int(m.group(1))
            def pages(name):
                mm = re.search(rf"{name}:\s+(\d+)", out)
                return int(mm.group(1)) if mm else 0
            used = (pages("Pages active") + pages("Pages wired down")
                    + pages("Pages occupied by compressor")) * page
            return round(used * 100 / total) if total else 0
        if sys.platform.startswith("linux"):
            info = {}
            for line in Path("/proc/meminfo").read_text().splitlines():
                k, v = line.split(":", 1)
                info[k] = int(v.strip().split()[0])
            total, avail = info.get("MemTotal", 0), info.get("MemAvailable", 0)
            return round((total - avail) * 100 / total) if total else 0
        if sys.platform == "win32":
            out = _run(["wmic", "OS", "get",
                        "FreePhysicalMemory,TotalVisibleMemorySize", "/value"])
            free = re.search(r"FreePhysicalMemory=(\d+)", out)
            total = re.search(r"TotalVisibleMemorySize=(\d+)", out)
            if free and total and int(total.group(1)):
                t, f = int(total.group(1)), int(free.group(1))
                return round((t - f) * 100 / t)
        return 0

    # ---------- 网速（字节计数器两次采样求差）----------
    def _net_bytes(self) -> tuple:
        """返回 (总下行字节, 总上行字节)，聚合所有非回环网卡"""
        rx = tx = 0
        if sys.platform == "darwin":
            seen = set()
            for line in _run(["netstat", "-ib"]).splitlines()[1:]:
                f = line.split()
                if len(f) >= 10 and f[0] not in seen and not f[0].startswith("lo"):
                    try:
                        rx += int(f[-5])
                        tx += int(f[-2])
                        seen.add(f[0])
                    except ValueError:
                        continue
        elif sys.platform.startswith("linux"):
            for line in Path("/proc/net/dev").read_text().splitlines()[2:]:
                name, data = line.split(":", 1)
                if name.strip() == "lo":
                    continue
                f = data.split()
                rx += int(f[0])
                tx += int(f[8])
        elif sys.platform == "win32":
            nums = re.findall(r"(\d+)\s+(\d+)\s*$",
                              _run(["netstat", "-e"]), re.MULTILINE)
            if nums:
                rx, tx = int(nums[0][0]), int(nums[0][1])
        return rx, tx

    # ---------- 电池 ----------
    def _battery(self):
        """返回 {'pct': 0-100, 'charging': bool, 'plugged': bool} 或 None"""
        if sys.platform == "darwin":
            out = _run(["pmset", "-g", "batt"])
            m = re.search(r"(\d+)%;\s*(\w[\w ]*?);", out)
            if not m:
                return None
            status = m.group(2).strip()
            plugged = "AC Power" in out or status in ("charging", "charged", "finishing charge")
            return {"pct": int(m.group(1)),
                    "charging": status == "charging",
                    "plugged": plugged}
        if sys.platform.startswith("linux"):
            for bat in Path("/sys/class/power_supply").glob("BAT*"):
                try:
                    pct = int((bat / "capacity").read_text().strip())
                    status = (bat / "status").read_text().strip()
                    return {"pct": pct,
                            "charging": status == "Charging",
                            "plugged": status in ("Charging", "Full")}
                except OSError:
                    continue
            return None
        if sys.platform == "win32":
            out = _run(["wmic", "Path", "Win32_Battery", "Get",
                        "EstimatedChargeRemaining,BatteryStatus", "/value"])
            pct = re.search(r"EstimatedChargeRemaining=(\d+)", out)
            st = re.search(r"BatteryStatus=(\d+)", out)
            if pct:
                code = int(st.group(1)) if st else 0
                return {"pct": int(pct.group(1)),
                        "charging": code == 2,
                        "plugged": code in (2, 3, 6, 7, 8, 9)}
        return None

    def _loop(self):
        prev_net, prev_t = self._net_bytes(), time.time()
        while True:
            time.sleep(REFRESH)
            try:
                cpu, mem = self._cpu_pct(), self._mem_pct()
                net, now = self._net_bytes(), time.time()
                dt = max(now - prev_t, 0.001)
                down = max(0, (net[0] - prev_net[0]) / dt / 1024)
                up = max(0, (net[1] - prev_net[1]) / dt / 1024)
                prev_net, prev_t = net, now
                data = {
                    "cpu": cpu, "mem": mem,
                    "down_kbps": round(down), "up_kbps": round(up),
                    "battery": self._battery(),
                }
                with self._lock:
                    self._data = data
            except Exception as e:
                print(f"[sysmon] 采样失败: {e}")
