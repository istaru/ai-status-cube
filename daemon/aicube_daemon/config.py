# AI 状态摆件 · 采集器全局配置
# 仅依赖标准库，macOS / Windows / Linux 通用。

from pathlib import Path

# ---- 网络 ----
TCP_PUSH_PORT = 8462      # 摆件（或模拟摆件）连这个端口，daemon 持续推送状态 JSON 行
HTTP_INGEST_PORT = 8463   # Claude Code statusLine 钩子把 JSON POST 到这个端口
UDP_BEACON_PORT = 8464    # daemon 每 2 秒广播一次自己的存在，摆件借此自动发现 daemon
UDP_BEACON_INTERVAL = 2.0
UDP_BEACON_MAGIC = "AICUBE1"  # 广播报文前缀，摆件用它过滤无关 UDP 包

PUSH_INTERVAL = 1.0       # 向摆件推送状态的周期（秒）

# ---- 状态判定 ----
WORKING_WINDOW = 10.0     # 最近 N 秒内有数据更新 → 判定该会话「工作中」
SESSION_EXPIRE = 30 * 60  # 会话超过 N 秒无更新 → 视为已关闭，从列表移除
IDLE_TO_CLOCK = 5 * 60    # 所有工具空闲/未运行持续 N 秒 → 摆件切换到时钟页

# ---- 数据源路径（跨平台：Path.home() 在三平台上都正确）----
CODEX_SESSIONS_DIR = Path.home() / ".codex" / "sessions"
CODEX_SESSION_FRESH = 6 * 60 * 60  # 只把 N 秒内有改动的会话文件视为「可能开着」

# ---- 空闲页轮换与电量提醒 ----
IDLE_PAGE_ROTATE = 15      # 空闲时 时钟页⇄系统页 的轮换周期（秒）
BATTERY_LOW = 20           # 电量 ≤ N% 且未接电 → 红色横幅「请充电」
BATTERY_LOW_CLEAR = 25     # 电量回升到 N% 以上（或接电）→ 横幅消失（滞回，防抖动）

# ---- 天气（只在时钟页显示）----
WEATHER_REFRESH = 15 * 60  # 天气刷新周期（秒）
WEATHER_RETRY = 60         # 拉取失败后的重试间隔（秒）
# 开代理时 IP 定位到的是代理出口城市；需要锁定真实位置时填 (纬度, 经度, "城市名")，
# 例如 FIXED_LOCATION = (39.9042, 116.4074, "北京")。None = 用 IP 自动定位。
FIXED_LOCATION = None  # 或 (纬度, 经度, "城市名")

# ---- 工具槽位（摆件上的三行，顺序即显示顺序）----
TOOL_SLOTS = ["claude", "codex", "grok"]
