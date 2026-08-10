# 采集器插件（Collector）基类。
# 每个被监控的工具对应一个插件；工具未安装时输出恒为「未运行」（见 CONTEXT.md）。
# 采集器是 ToolStatusSource：poll(now) → ToolStatus。是否存活经 ProcessProbe 端口
# 注入（依赖倒置），采集器因此不直接依赖具体的进程列表实现。
# ProcessProbe 端口统一收在 use_cases/interfaces.py，与其余端口同处。

import threading
from abc import ABC, abstractmethod

from ...entities.collector_state import CollectorState
from ...entities.tool_status import ToolStatus
from ...use_cases.interfaces import ProcessProbe


class Collector(ABC):
    tool: str

    def __init__(self, probe: ProcessProbe):
        self.state = CollectorState(tool=self.tool)
        self._probe = probe
        self._state_lock = threading.Lock()

    def mark_error(self, now: float, hold: float):
        """报错事件打点：机器人在接下来 hold 秒内显示皱眉表情（A8）"""
        # 多次或乱序事件只允许延长保持时间，不能提前截断皱眉动画。
        with self._state_lock:
            self.state.error_until = max(self.state.error_until, now + hold)

    def aggregate(self, *args, **kwargs) -> ToolStatus:
        """在轮询线程与 HTTP 报错线程之间保护共享表情状态。"""
        with self._state_lock:
            return self.state.aggregate(*args, **kwargs)

    @abstractmethod
    def poll(self, now: float) -> ToolStatus:
        """返回该工具此刻的聚合状态"""
