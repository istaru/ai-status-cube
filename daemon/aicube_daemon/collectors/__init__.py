# 采集器插件（Collector）基类
# 每个被监控的工具对应一个插件；工具未安装时输出恒为「未运行」（见 CONTEXT.md）。

from abc import ABC, abstractmethod

from ..models import CollectorState, ToolStatus


class Collector(ABC):
    tool: str

    def __init__(self):
        self.state = CollectorState(tool=self.tool)

    def mark_error(self, now: float, hold: float):
        """报错事件打点：机器人在接下来 hold 秒内显示皱眉表情（A8）"""
        self.state.error_until = now + hold

    @abstractmethod
    def poll(self, now: float) -> ToolStatus:
        """返回该工具此刻的聚合状态"""
