# AI 状态摆件 · 采集器全局配置
# 仅依赖标准库，macOS / Windows / Linux 通用。

from pathlib import Path

# ---- 网络 ----
TCP_PUSH_PORT = 8462      # 摆件（或模拟摆件）连这个端口，daemon 持续推送状态 JSON 行
HTTP_INGEST_PORT = 8463   # 本机打点与摆件 /audio 共用的 HTTP 端口
HTTP_INGEST_BIND = "0.0.0.0"  # /audio 需被局域网内的摆件访问
UDP_BEACON_PORT = 8464    # daemon 每 2 秒广播一次自己的存在，摆件借此自动发现 daemon
UDP_BEACON_INTERVAL = 2.0
UDP_BEACON_MAGIC = "AICUBE1"  # 广播报文前缀，摆件用它过滤无关 UDP 包

# ---- 语音上行（V2' 第一条垂直切片）----
AUDIO_SAMPLE_RATE = 16000
AUDIO_CHANNELS = 1
AUDIO_SAMPLE_WIDTH = 2
AUDIO_MAX_SECONDS = 8
AUDIO_MAX_BYTES = (AUDIO_SAMPLE_RATE * AUDIO_CHANNELS * AUDIO_SAMPLE_WIDTH
                   * AUDIO_MAX_SECONDS)
# 音频属于本地调试产物，不进入 dist，也不随仓库提交。
AUDIO_CAPTURE_DIR = Path(__file__).resolve().parents[1] / "var" / "audio"

# ---- 本地语音识别与喇叭测试 ----
WHISPER_CPP_COMMAND = "whisper-cli"
WHISPER_MODEL_PATH = Path(__file__).resolve().parents[1] / "models" / "ggml-base-q5_1.bin"
WHISPER_LANGUAGE = "zh"
WHISPER_TIMEOUT_SECONDS = 15.0
SPEAKER_TEST_COMMAND_TTL = 20.0

PUSH_INTERVAL = 1.0       # 向摆件推送状态的周期（秒）

# ---- 状态判定 ----
WORKING_WINDOW = 10.0     # 最近 N 秒内有数据更新 → 判定该会话「工作中」
SESSION_EXPIRE = 30 * 60  # 会话超过 N 秒无更新 → 视为已关闭，从列表移除

# ---- 表情（A8：机器人按 AI 状态换表情）----
CTX_SWEAT_PCT = 80        # 上下文 ≥ N% → 机器人冒汗（与进度条变红同阈值）
CTX_SWEAT_CLEAR_PCT = 75  # 已冒汗时降到 N% 或以下才恢复，避免表情在阈值附近抖动
ERROR_FACE_HOLD = 30.0    # 收到报错事件后，皱眉表情保持 N 秒

# ---- 对话字幕页（A6）----
CHAT_PAGE_HOLD = 10.0     # 最后一条字幕事件后 N 秒无动静 → 退出字幕页
CHAT_MAX_LINES = 6        # 字幕页保留的最近对话条数

# ---- 亮度/夜间模式（A7）----
# daemon 按本地时间推 brightness 百分比，真机固件映射到 BLK 引脚 PWM 占空比；
# 模拟摆件/预览页以整体变暗近似。
NIGHT_START = 23          # 夜间开始（小时，本地时间）
NIGHT_END = 7             # 夜间结束（小时）
BRIGHTNESS_DAY = 100      # 白天背光 %
BRIGHTNESS_NIGHT = 25     # 夜间背光 %

# ---- 数据源路径（跨平台：Path.home() 在三平台上都正确）----
CODEX_SESSIONS_DIR = Path.home() / ".codex" / "sessions"
CODEX_SESSION_FRESH = 6 * 60 * 60  # 只把 N 秒内有改动的会话文件视为「可能开着」

CLAUDE_PROJECTS_DIR = Path.home() / ".claude" / "projects"
CLAUDE_SESSION_FRESH = 6 * 60 * 60

GEMINI_TMP_DIR = Path.home() / ".gemini" / "tmp"        # Gemini CLI 每项目一个 hash 目录
GEMINI_SETTINGS = Path.home() / ".gemini" / "settings.json"  # 模型名从这里读
GEMINI_SESSION_FRESH = 6 * 60 * 60

# ---- 电量提醒 ----
BATTERY_LOW = 20           # 电量 ≤ N% 且未接电 → 红色横幅「请充电」
BATTERY_LOW_CLEAR = 25     # 电量回升到 N% 以上（或接电）→ 横幅消失（滞回，防抖动）

# ---- 天气（所有页面共用左上角状态栏）----
WEATHER_REFRESH = 15 * 60  # 天气刷新周期（秒）
WEATHER_RETRY = 60         # 拉取失败后的重试间隔（秒）
# 开代理时 IP 定位到的是代理出口城市；需要锁定真实位置时填 (纬度, 经度, "城市名")，
# 例如 FIXED_LOCATION = (39.9042, 116.4074, "北京")。None = 用 IP 自动定位。
FIXED_LOCATION = None  # 或 (纬度, 经度, "城市名")

# ---- 工具槽位（摆件总览页的格子，顺序即显示顺序）----
TOOL_SLOTS = ["claude", "codex", "grok", "gemini"]

# ---- OTA 在线升级（见 docs/adr/0005-OTA在线升级.md）----
# 设备端口独立于 HTTP_INGEST_PORT：8463 绑 0.0.0.0 是为了让摆件的 /audio 录音
# 能进来，/event、/chat 仍按来源 IP 只收本机。这个端口同样绑
# 0.0.0.0，只提供 /firmware.bin 与 /device，与收数据的入站口职责分开。
HTTP_DEVICE_PORT = 8465
# 已发布的固件放这儿。编译产物待在 .pio 里不算发布——必须显式跑 publish。
FIRMWARE_DIST_DIR = Path(__file__).resolve().parents[1] / "dist"
FIRMWARE_BUILD_PATH = (Path(__file__).resolve().parents[2]
                       / "firmware" / ".pio" / "build" / "aicube" / "firmware.bin")
