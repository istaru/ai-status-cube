# Grok 采集器 · 占位插件
# 本机尚未安装任何 grok CLI（见 ADR 讨论：槽位保留，装了再实现）。
# 在实现真实采集之前，本插件恒输出「未运行」。

from .base import Collector
from ...entities.tool_status import ToolStatus


class GrokCollector(Collector):
    tool = "grok"

    def poll(self, now: float) -> ToolStatus:
        return ToolStatus(tool=self.tool, status="offline")
