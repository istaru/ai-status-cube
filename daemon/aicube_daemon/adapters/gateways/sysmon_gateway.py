# 适配器：系统监控网关（SysMon Gateway）
# 实现 SystemMonitor 端口。后台线程每 REFRESH 秒采一次，get() 返回最近快照。
# 网速由字节计数两次采样求差在这里算；单次平台采样在同目录 system_probe。

import threading
import time

from ...use_cases.interfaces import SystemMonitor

REFRESH = 2.0


class SysMonGateway(SystemMonitor):
    def __init__(self, probe):
        self._probe = probe
        self._lock = threading.Lock()
        self._data = None
        threading.Thread(target=self._loop, daemon=True, name="sysmon").start()

    def get(self):
        with self._lock:
            return self._data

    def _loop(self):
        prev_net, prev_t = self._probe.net_bytes(), time.time()
        while True:
            time.sleep(REFRESH)
            try:
                cpu, mem = self._probe.cpu_pct(), self._probe.mem_pct()
                net, now = self._probe.net_bytes(), time.time()
                dt = max(now - prev_t, 0.001)
                down = max(0, (net[0] - prev_net[0]) / dt / 1024)
                up = max(0, (net[1] - prev_net[1]) / dt / 1024)
                prev_net, prev_t = net, now
                data = {
                    "cpu": cpu, "mem": mem,
                    "down_kbps": round(down), "up_kbps": round(up),
                    "battery": self._probe.battery(),
                }
                with self._lock:
                    self._data = data
            except Exception as e:
                print(f"[sysmon] 采样失败: {e}")
