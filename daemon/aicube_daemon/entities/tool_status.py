# 领域实体：工具状态（Tool Status）
# 语义见项目根目录 CONTEXT.md：
#   多会话时取「最近活跃会话」的模型与上下文，附会话数角标；
#   状态灯只要任一会话工作中即为工作中。

from dataclasses import dataclass


@dataclass
class SessionInfo:
    """某工具的一个会话快照"""
    session_id: str
    last_update: float = 0.0   # 该会话最后一次产生状态更新的 Unix 时间
    model: str = ""
    context_pct: int = 0       # 上下文占用百分比 0-100


@dataclass
class ToolStatus:
    """摆件上一行的内容"""
    tool: str                  # claude / codex / grok / gemini
    status: str = "offline"    # working / idle / offline
    model: str = ""
    context_pct: int = 0
    sessions: int = 0          # 会话数角标
    mood: str = "sleep"        # 机器人表情：work / sleep / sweat / error（A8）

    def to_dict(self) -> dict:
        return {
            "id": self.tool,
            "status": self.status,
            "model": self.model,
            "context_pct": self.context_pct,
            "sessions": self.sessions,
            "mood": self.mood,
        }
