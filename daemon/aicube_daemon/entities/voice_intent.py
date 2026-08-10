# 领域规则：把 ASR 文本映射成当前支持的固定语音意图。

import unicodedata


SPEAKER_TEST_INTENT = "speaker_test"


def normalize_asr_text(text: str) -> str:
    """去掉空白和标点，保留中文内容，便于固定词匹配。"""
    normalized = "".join(
        character for character in (text or "")
        if not character.isspace()
        and not unicodedata.category(character).startswith("P")
    )
    # 中文 ASR 模型可能输出繁体字；这里只做当前固定词所需的最小归一化。
    return normalized.replace("音樂", "音乐")


def intent_for(text: str):
    """第一版只认“播放音乐”，不把近义说法当成播放指令。"""
    if normalize_asr_text(text) == "播放音乐":
        return SPEAKER_TEST_INTENT
    return None
