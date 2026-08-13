# 驱动：天气数据源（Open-Meteo + IP 定位）
# IP 定位 + Open-Meteo（免费、无 key）。只负责「拉一次天气」这件网络 I/O，
# 定时刷新/缓存/失败保留旧值在适配器层（WeatherGateway）。
# 注意：开代理时 IP 定位到的是代理出口城市，fixed_location 可手动锁定。

import json
import urllib.request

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


class OpenMeteoSource:
    def __init__(self, fixed_location=None):
        self._fixed_location = fixed_location

    def _locate(self):
        if self._fixed_location:
            return self._fixed_location
        geo = _get_json("http://ip-api.com/json/?lang=zh-CN&fields=status,city,lat,lon")
        if geo.get("status") != "success":
            raise RuntimeError(f"IP 定位失败: {geo}")
        return geo["lat"], geo["lon"], geo.get("city", "")

    def fetch(self) -> dict:
        """拉一次天气，失败抛异常（由上层决定重试与保留旧值）。"""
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
