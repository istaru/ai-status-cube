# 天气模块：IP 定位 + Open-Meteo（免费、无 key）
# 在所有页面共用的左上角状态栏显示（见 CONTEXT.md）。由 daemon 拉取、随状态推送，
# 摆件保持哑终端——换气象源不用重烧固件。
# 注意：开代理时 IP 定位到的是代理出口城市，config.FIXED_LOCATION 可手动锁定。

import json
import threading
import time
import urllib.request

from . import config

# WMO 天气码 → 中文现象（Open-Meteo 用 WMO 标准码）
_WMO = {
    0: "晴", 1: "多云转晴", 2: "多云", 3: "阴",
    45: "雾", 48: "雾凇",
    51: "毛毛雨", 53: "毛毛雨", 55: "毛毛雨",
    61: "小雨", 63: "中雨", 65: "大雨",
    66: "冻雨", 67: "冻雨",
    71: "小雪", 73: "中雪", 75: "大雪", 77: "雪粒",
    80: "阵雨", 81: "阵雨", 82: "强阵雨",
    85: "阵雪", 86: "阵雪",
    95: "雷阵雨", 96: "雷阵雨伴冰雹", 99: "雷阵雨伴冰雹",
}


def _get_json(url: str) -> dict:
    req = urllib.request.Request(url, headers={"User-Agent": "aicube-daemon"})
    with urllib.request.urlopen(req, timeout=10) as resp:
        return json.loads(resp.read())


class WeatherService:
    """后台线程定期刷新，get() 随时返回最近一次成功的数据（可能为 None）"""

    def __init__(self):
        self._lock = threading.Lock()
        self._data = None  # dict 或 None（Python 3.9 兼容，不用 | 联合类型标注）
        threading.Thread(target=self._loop, daemon=True, name="weather").start()

    def get(self):
        with self._lock:
            return self._data

    def _locate(self) -> tuple[float, float, str]:
        if config.FIXED_LOCATION:
            return config.FIXED_LOCATION
        geo = _get_json("http://ip-api.com/json/?lang=zh-CN&fields=status,city,lat,lon")
        if geo.get("status") != "success":
            raise RuntimeError(f"IP 定位失败: {geo}")
        return geo["lat"], geo["lon"], geo.get("city", "")

    def _fetch(self) -> dict:
        lat, lon, city = self._locate()
        w = _get_json(
            "https://api.open-meteo.com/v1/forecast"
            f"?latitude={lat}&longitude={lon}"
            "&current=temperature_2m,weather_code"
            "&daily=temperature_2m_max,temperature_2m_min"
            "&timezone=auto&forecast_days=1"
        )
        cur = w.get("current", {})
        daily = w.get("daily", {})
        return {
            "city": city,
            "temp": round(cur.get("temperature_2m", 0)),
            "desc": _WMO.get(cur.get("weather_code"), "未知"),
            "tmax": round((daily.get("temperature_2m_max") or [0])[0]),
            "tmin": round((daily.get("temperature_2m_min") or [0])[0]),
        }

    def _loop(self):
        while True:
            try:
                data = self._fetch()
                with self._lock:
                    self._data = data
                print(f"[weather] {data['city']} {data['desc']} {data['temp']}°C "
                      f"({data['tmin']}~{data['tmax']}°C)")
                time.sleep(config.WEATHER_REFRESH)
            except Exception as e:
                # 失败保留旧数据（旧天气比没天气强），短间隔重试
                print(f"[weather] 刷新失败，{config.WEATHER_RETRY}s 后重试: {e}")
                time.sleep(config.WEATHER_RETRY)
