# 领域规则：状态帧的展示决策（Display Rules）
# 「推什么」里那些与技术栈无关的业务规则：昼夜背光、页面选择、低电横幅滞回。
# 纯函数 / 纯状态机——不碰时间源、不碰磁盘、也不 import 任何配置：所有阈值都由
# 外层（用例）以参数注入，实体因此对 config 一无所知。


def brightness_for(hour: int, night_start: int, night_end: int,
                   bright_day: int, bright_night: int) -> int:
    """夜间模式（A7）：night_start~night_end 之间降背光，其余时段全亮"""
    night = hour >= night_start or hour < night_end
    return bright_night if night else bright_day


def pick_page(has_tools: bool) -> str:
    """常规页面决策：有 AI 工具看总览，无 AI 工具看屏保。"""
    return "overview" if has_tools else "saver"


class BatteryBanner:
    """电量横幅（A4）的滞回规则。低电用滞回避免在阈值附近闪烁。
    阈值构造时注入，跨帧状态（锁存位）藏在实例里，是一个纯粹的业务状态机。"""

    def __init__(self, low: int, low_clear: int):
        self._low = low                # 低于此且未接电 → 触发低电横幅
        self._low_clear = low_clear     # 回升越过此值 → 解除（滞回上界）
        self._low_latched = False       # 低电横幅的滞回锁存

    def evaluate(self, system: dict):
        """输入系统数据，返回横幅 dict 或 None。会推进内部锁存状态。"""
        bat = (system or {}).get("battery")
        if not bat:
            return None
        if bat["pct"] <= self._low and not bat["plugged"]:
            self._low_latched = True
        elif bat["plugged"] or bat["pct"] > self._low_clear:
            self._low_latched = False
        if self._low_latched:
            return {"level": "warn", "text": f"电量 {bat['pct']}%，请充电"}
        if bat["pct"] >= 100 and bat["plugged"]:
            return {"level": "ok", "text": "已充满，请拔充电器"}
        return None
