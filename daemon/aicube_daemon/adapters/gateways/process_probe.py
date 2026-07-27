# 适配器：带缓存的进程探测（Cached Process Probe）
# 实现采集器依赖的 ProcessProbe 端口。进程列表拉取不便宜，3 秒内复用结果。
# 真正拉清单/匹配的原始 I/O 在同目录 process_list（经组合根注入）。

import time

from ...use_cases.interfaces import ProcessProbe


class CachedProcessProbe(ProcessProbe):
    def __init__(self, process_list, ttl: float = 3.0):
        self._list = process_list
        self._ttl = ttl
        self._cache = None  # type: tuple  # (stamp, listing)

    def is_alive(self, name: str) -> bool:
        now = time.time()
        if self._cache and now - self._cache[0] < self._ttl:
            listing = self._cache[1]
        else:
            listing = self._list.snapshot()
            self._cache = (now, listing)
        return self._list.contains(listing, name)
