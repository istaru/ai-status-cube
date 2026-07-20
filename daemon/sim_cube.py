# 终端模拟摆件：在真硬件到货前，用终端窗口模拟 2.0 寸 ST7789 屏（320×240，见 ADR-0004）的显示逻辑
# 连接 daemon 的 TCP 推送端口，渲染总览页 / 时钟页 / 系统页 / 对话字幕页 / 屏保页；
# 启动时先播放开机动画（节日日期附彩蛋问候，见 BOOT_EGGS）。
# 运行：python3 sim_cube.py            （daemon 需先启动；页面跟随 daemon 逻辑）
#       python3 sim_cube.py clock      （强制预览时钟页，不等空闲 5 分钟）
#       python3 sim_cube.py system     （强制预览系统页）
#       python3 sim_cube.py chat       （强制预览对话字幕页；无对话数据时显示占位）

import datetime
import json
import re
import socket
import sys
import time
import unicodedata

HOST = "127.0.0.1"
PORT = 8462

BOX_W = 44  # 内容区可见列宽（终端列，中文按 2 列算），所有行按此对齐；
            # 屏幕是 320×240（比旧的 240×240 方屏横向多 33%），模型名字段相应放宽
ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")

# 每个 AI 一张自家品牌色的 YOY 字母脸（真屏幕/预览页用像素字体 + 状态动画，
# 空闲=小写 yoy 变暗打盹）：
#   Claude=橙，Codex=绿，Grok=灰白，Gemini=蓝
ROBOT_COLOR = {
    "claude": "\033[38;2;217;119;87m",
    "codex":  "\033[38;2;16;163;127m",
    "grok":   "\033[38;2;180;190;200m",
    "gemini": "\033[38;2;108;158;255m",
}
# A8 表情系统：daemon 按状态推导 mood（报错皱眉 > 上下文快满冒汗 > 工作 > 睡眠），
# 这里只按 mood 选表情帧。表情是"YOY 字母脸"（真屏幕/预览页用像素字体渲染，
# 工作呼吸/睡眠打盹/冒汗抖动/报错闪烁的动效在真机和预览页做，终端只轮播帧）。
# 所有帧可见宽度都是 3 列，保证对齐。
ROBOT_FACES = {
    "work":  ["YOY", "YoY", "YOY", "YoY"],  # 工作中：O 一张一合≈说话呼吸
    "sweat": ["Y0Y", "Y0Y"],                # 上下文快满：O 憋成 0
    "error": ["YxY", "YxY", "YxY"],         # 报错：x 眼
    "sleep": ["yoy"],                       # 空闲：小写打盹
}
DIM_MARK = "\033[38;2;110;115;125m"
ERR_MARK = "\033[38;2;255;77;94m"   # 报错表情用红色（同预览页 --danger）
NAME = {"claude": "Claude", "codex": "Codex", "grok": "Grok", "gemini": "Gemini"}

# 对话字幕页（A6）：佑伊机器人三态表情（YOY 字母脸，真屏幕/预览页配状态动画）
CHAT_FACES = {
    "listening": (["Y·Y", "Y·Y"], "聆听中…"),
    "thinking":  (["Y~Y", "Y~Y"], "思考中…"),
    "speaking":  (["YOY", "YoY"], "回答中"),
}
CHAT_MARK = "\033[38;2;127;212;255m"  # 佑伊=天蓝（同预览页 --chat）

# 开机彩蛋（A11）：节日当天开机动画的问候语换成彩蛋版
BOOT_EGGS = {
    (1, 1):   "🎉 新年快乐！",
    (10, 24): "1024 程序员节快乐！",
    (12, 25): "🎄 圣诞快乐！",
}
_frame = 0  # 全局帧计数：daemon 每秒推一帧，动画随推送节拍前进


def mark(tool_id: str, mood: str) -> str:
    frames = ROBOT_FACES.get(mood) or ROBOT_FACES["sleep"]
    face = frames[_frame % len(frames)]
    if mood in ("error", "sweat"):
        # 新版设计：报错和冒汗都整脸变红（同预览页 --danger）
        color = ERR_MARK
    elif mood == "sleep":
        color = DIM_MARK
    else:
        color = ROBOT_COLOR.get(tool_id, "\033[0m")
    return f"{color}{face}\033[0m"
HILITE = "\033[7m"   # 反显 = 工作行高亮
RESET = "\033[0m"
CLEAR = "\033[2J\033[H"
BAR_W = 6  # 上下文进度条格数


def _fmt_speed(kbps: float) -> str:
    return f"{kbps / 1024:.1f}M/s" if kbps >= 1024 else f"{kbps:.0f}K/s"


def _vwidth(s: str) -> int:
    # 中文/全角字符终端占 2 列，ANSI 颜色码不占列；len() 按这个算才不会把边框顶歪
    total = 0
    for ch in ANSI_RE.sub("", s):
        total += 2 if unicodedata.east_asian_width(ch) in ("W", "F") else 1
    return total


def _pad(s: str, width: int = BOX_W, align: str = "<") -> str:
    gap = max(width - _vwidth(s), 0)
    if align == ">":
        return " " * gap + s
    if align == "^":
        left = gap // 2
        return " " * left + s + " " * (gap - left)
    return s + " " * gap


def _line(content: str = "", align: str = "<") -> str:
    return "│" + _pad(content, BOX_W, align) + "│"


def _wrap(s: str, width: int) -> list:
    """按终端可见宽度折行（中文 2 列），字幕长句用"""
    out, cur, w = [], "", 0
    for ch in s:
        cw = 2 if unicodedata.east_asian_width(ch) in ("W", "F") else 1
        if w + cw > width:
            out.append(cur)
            cur, w = ch, cw
        else:
            cur += ch
            w += cw
    if cur:
        out.append(cur)
    return out


def _title_line(text: str) -> str:
    gap = max(BOX_W - _vwidth(text) - 2, 0)
    left = gap // 2
    return "┌" + "─" * left + " " + text + " " + "─" * (gap - left) + "┐"


def ctx_bar(pct: int) -> str:
    filled = min(BAR_W, round(pct / 100 * BAR_W))
    bar = "#" * filled + "·" * (BAR_W - filled)
    return f"\033[91m{bar}\033[0m" if pct >= 80 else bar  # ≥80% 变红，提醒该 /compact 了


def _left_bar(tool_id: str, status: str) -> str:
    # 工作行左侧色条：与反显高亮配合，不工作的行留一格空白占位对齐
    if status != "working":
        return " "
    return f"{ROBOT_COLOR.get(tool_id, RESET)}▎{RESET}"


def render(state: dict) -> str:
    # 夜间模式（A7）：真机是 BLK PWM 降背光，终端无法调亮度，标题挂 🌙 近似
    brightness = state.get("brightness", 100)
    title = "AI 状态摆件（模拟 320×240）"
    if brightness < 100:
        title += f"🌙{brightness}%"
    lines = [CLEAR + _title_line(title)]
    alert = state.get("alert")
    if alert:
        color = "\033[41;97m" if alert["level"] == "warn" else "\033[42;30m"
        lines.append(_line(f"{color}{_pad(alert['text'], BOX_W, '^')}{RESET}"))
    if state.get("page") == "system":
        s = state.get("system") or {}
        bat = s.get("battery")
        bat_line = (f"电池 {bat['pct']}%" + ("（充电中）" if bat["charging"] else "")
                    ) if bat else "无电池"
        lines += [
            _line(f"  CPU  {s.get('cpu', 0):>3}%"),
            _line(f"  内存 {s.get('mem', 0):>3}%"),
            _line(f"  ↓{_fmt_speed(s.get('down_kbps', 0)):>8}  ↑{_fmt_speed(s.get('up_kbps', 0)):>8}"),
            _line(f"  {bat_line}"),
            _line(f"{state['date']} {state['time']}", "^"),
        ]
    elif state.get("page") == "chat":
        # 对话字幕页（A6）：佑伊三态表情 + 最近几条对话滚动字幕
        c = state.get("chat") or {}
        faces, label = CHAT_FACES.get(c.get("state"), CHAT_FACES["listening"])
        face = f"{CHAT_MARK}{faces[_frame % len(faces)]}{RESET}"
        lines.append(_line(f" {face} 佑伊 · {label}"))
        rows = []
        for ln in c.get("lines") or []:
            who = "你" if ln["role"] == "user" else "智"
            rows += _wrap(f"{who}: {ln['text']}", BOX_W - 2)
        if not rows:
            rows = ["（等待对话…）"]
        for r in rows[-4:]:  # 只显示最近 4 行，近似真屏幕的滚动字幕
            lines.append(_line(" " + r))
        lines.append(_line(f"{state['date']} {state['time']}", "^"))
    elif state.get("page") == "saver":
        # 屏保页（A10）：深夜空闲的低亮度画面，真机上是像素画 + 呼吸动画；
        # 终端用 星星闪烁 + 睡眠机器人吐 z 近似呼吸节拍
        stars = ["·  ✦    ·   ✧    ·", "✧  ·    ✦   ·    ✧"][_frame % 2]
        zz = ["", "z", "zZ", "z"][_frame % 4]
        lines += [
            _line(),
            _line(f"{DIM_MARK}{stars}{RESET}", "^"),
            _line(f"{DIM_MARK}[-_-] {zz}{RESET}", "^"),
            _line(f"{DIM_MARK}{state['time']}{RESET}", "^"),
            _line(),
        ]
    elif state.get("page") == "clock":
        w = state.get("weather")
        weather_line = (f"{w['city']} {w['desc']} {w['temp']}° "
                        f"({w['tmin']}~{w['tmax']}°)") if w else "（天气获取中…）"
        lines += [
            _line(),
            _line(state["date"], "^"),
            _line(state["time"], "^"),
            _line(weather_line, "^"),
        ]
    else:
        tools = state.get("tools", [])
        if not tools:
            lines.append(_line("（没有运行中的 AI）", "^"))
        for t in tools:
            # 老版 daemon 不推 mood 字段时，按 status 退化成 工作/睡眠 两态
            mood = t.get("mood") or ("work" if t["status"] == "working" else "sleep")
            m = mark(t["id"], mood)
            bar = _left_bar(t["id"], t["status"])
            model = (t["model"] or "—")[:14]  # 320 宽比 240 方屏多出的横向空间，多截几个字符
            pct = t["context_pct"]
            ctx = f"{ctx_bar(pct)} {pct:>3}%"
            badge = f"×{t['sessions']}" if t["sessions"] > 1 else "  "
            content = f"{bar}{m} {NAME[t['id']]:<7}{model:<15}{ctx} {badge}"
            if t["status"] == "working":
                # 反显不能盖住彩色标志/左侧色条，高亮从名字开始
                content = (f"{bar}{m} {HILITE}{NAME[t['id']]:<7}{model:<15}"
                           f"{ctx} {badge}{RESET}")
            lines.append(_line(content))
        lines.append(_line(f"{state['date']} {state['time']}", "^"))
    lines.append("└" + "─" * BOX_W + "┘")
    return "\n".join(lines)


def boot_frames(today: "datetime.date" = None) -> list:
    """开机动画（A11）：logo 亮起 → yoy 睡醒变 YOY → 打招呼；节日换彩蛋问候。
    真机上电即播，不依赖 daemon，所以放在连接之前。"""
    today = today or datetime.date.today()
    greeting = BOOT_EGGS.get((today.month, today.day), "你好！")
    color = ROBOT_COLOR["claude"]
    frames = []
    for face, msg in [("yoy", ""), ("YOY", ""), (f"{color}YoY{RESET}", greeting)]:
        frames.append("\n".join([
            CLEAR + _title_line("YOY"),
            _line(),
            _line(face, "^"),
            _line(msg, "^"),
            _line(),
            "└" + "─" * BOX_W + "┘",
        ]))
    return frames


def play_boot():
    for f in boot_frames():
        sys.stdout.write(f + "\n")
        sys.stdout.flush()
        time.sleep(0.5)


def main():
    force_page = sys.argv[1] if len(sys.argv) > 1 else None
    pages = ("clock", "system", "overview", "chat", "saver")
    if force_page and force_page not in pages:
        print(f"未知页面「{force_page}」，可选：{' / '.join(pages)}")
        sys.exit(1)
    play_boot()
    print(f"连接采集器 {HOST}:{PORT} …")
    try:
        sock = socket.create_connection((HOST, PORT), timeout=5)
    except OSError as e:
        print(f"连接失败：{e}（daemon 启动了吗？）")
        sys.exit(1)
    buf = b""
    while True:
        chunk = sock.recv(4096)
        if not chunk:
            print("daemon 已断开")
            break
        buf += chunk
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            try:
                state = json.loads(line)
            except json.JSONDecodeError:
                continue
            global _frame
            _frame += 1  # 动画帧随推送节拍前进
            if force_page:
                state["page"] = force_page  # 预览模式：数据每帧都全量推送，页面可随意切
            # 整帧一次性写出，避免清屏序列与内容分批到达造成的边框残影
            sys.stdout.write(render(state) + "\n")
            sys.stdout.flush()


if __name__ == "__main__":
    main()
