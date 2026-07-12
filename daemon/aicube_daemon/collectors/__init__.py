# 采集器插件（Collector）基类
# 每个被监控的工具对应一个插件；工具未安装时输出恒为「未运行」（见 CONTEXT.md）。

from abc import ABC, abstractmethod

from ..models import CollectorState, ToolStatus


class Collector(ABC):
    tool: str

    def __init__(self):
        self.state = CollectorState(tool=self.tool)

    @abstractmethod
    def poll(self, now: float) -> ToolStatus:
        """返回该工具此刻的聚合状态"""
