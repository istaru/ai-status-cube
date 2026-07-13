# 终端模拟摆件：在真硬件到货前，用终端窗口模拟 2.0 寸 ST7789 屏（320×240，见 ADR-0004）的显示逻辑
# 连接 daemon 的 TCP 推送端口，渲染总览页 / 时钟页 / 系统页。
# 运行：python3 sim_cube.py            （daemon 需先启动；页面跟随 daemon 逻辑）
#       python3 sim_cube.py clock      （强制预览时钟页，不等空闲 5 分钟）
#       python3 sim_cube.py system     （强制预览系统页）

import json
import re
import socket
import sys
import unicodedata

HOST = "127.0.0.1"
PORT = 8462

BOX_W = 44  # 内容区可见列宽（终端列，中文按 2 列算），所有行按此对齐；
            # 屏幕是 320×240（比旧的 240×240 方屏横向多 33%），模型名字段相应放宽
ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")

# 每个 AI 一只自家品牌色的小机器人（终端字符近似版；真屏幕上是位图帧动画，
# 规格见设计稿：摇摆+打字+眨眼+天线呼吸，空闲=闭眼睡眠变暗）：
#   Claude=橙，Codex=绿，Grok=灰白
ROBOT_COLOR = {
    "claude": "\033[38;2;217;119;87m",
    "codex":  "\033[38;2;16;163;127m",
    "grok":   "\033[38;2;180;190;200m",
}
ROBOT_WORK = ["[•‿•]", "[•▿•]", "[•‿•]", "[◕‿◕]"]  # 工作中：表情轮播≈摇摆打字
ROBOT_SLEEP = "[-_-]"                                # 空闲：闭眼睡眠
DIM_MARK = "\033[38;2;110;115;125m"
NAME = {"claude": "Claude", "codex": "Codex", "grok": "Grok"}
_frame = 0  # 全局帧计数：daemon 每秒推一帧，动画随推送节拍前进


def mark(tool_id: str, status: str) -> str:
    color = ROBOT_COLOR.get(tool_id, "\033[0m")
    if status == "working":
        return f"{color}{ROBOT_WORK[_frame % len(ROBOT_WORK)]}\033[0m"
    return f"{DIM_MARK}{ROBOT_SLEEP}\033[0m"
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
    lines = [CLEAR + _title_line("AI 状态摆件（模拟 320×240）")]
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
            m = mark(t["id"], t["status"])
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


def main():
    force_page = sys.argv[1] if len(sys.argv) > 1 else None
    if force_page and force_page not in ("clock", "system", "overview"):
        print(f"未知页面「{force_page}」，可选：overview / clock / system")
        sys.exit(1)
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
