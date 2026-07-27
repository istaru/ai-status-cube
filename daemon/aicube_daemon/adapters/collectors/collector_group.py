"""采集器插件组：把多个 ToolStatusSource 聚合成一个 ToolStatusRegistry。
统一插件创建、轮询顺序与外部事件路由。具体插件的装配在组合根，不在这里。"""

from collections.abc import Iterable, Sequence

from ...entities.tool_status import ToolStatus
from ...use_cases.interfaces import ToolStatusRegistry


class CollectorGroup(ToolStatusRegistry):
    def __init__(self, collectors: Iterable, slots: Sequence[str]):
        self._collectors = {}
        for collector in collectors:
            if collector.tool in self._collectors:
                raise ValueError(f"重复的采集器插件：{collector.tool}")
            self._collectors[collector.tool] = collector
        self._slots = tuple(slots)

    def poll(self, now: float):
        return [self._poll_slot(tool, now) for tool in self._slots]

    def ingest_statusline(self, payload: dict) -> bool:
        collector = self._collectors.get("claude")
        if not collector:
            return False
        collector.ingest(payload)
        return True

    def mark_error(self, tool: str, now: float, hold: float) -> bool:
        collector = self._collectors.get(tool)
        if not collector:
            return False
        collector.mark_error(now, hold)
        return True

    def _poll_slot(self, tool: str, now: float) -> ToolStatus:
        collector = self._collectors.get(tool)
        return collector.poll(now) if collector else ToolStatus(tool=tool, status="offline")
