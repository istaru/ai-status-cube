# 适配器：天气网关（Weather Gateway）
# 实现 WeatherProvider 端口。后台线程定期刷新，get() 随时返回最近一次成功的
# 数据（可能为 None）。失败保留旧数据（旧天气比没天气强），短间隔重试。
# 真正的网络拉取在同目录 weather_source（经组合根注入）。

import threading
import time

from ...use_cases.interfaces import WeatherProvider


class WeatherGateway(WeatherProvider):
    def __init__(self, source, refresh_seconds, retry_seconds):
        self._source = source
        self._refresh_seconds = refresh_seconds
        self._retry_seconds = retry_seconds
        self._lock = threading.Lock()
        self._data = None  # dict 或 None（Python 3.9 兼容，不用 | 联合类型标注）
        threading.Thread(target=self._loop, daemon=True, name="weather").start()

    def get(self):
        with self._lock:
            return self._data

    def _loop(self):
        while True:
            try:
                data = self._source.fetch()
                with self._lock:
                    self._data = data
                print(f"[weather] {data['city']} {data['desc']} {data['temp']}°C "
                      f"({data['tmin']}~{data['tmax']}°C)")
                time.sleep(self._refresh_seconds)
            except Exception as e:
                # 失败保留旧数据（旧天气比没天气强），短间隔重试
                print(f"[weather] 刷新失败，{self._retry_seconds}s 后重试: {e}")
                time.sleep(self._retry_seconds)
