# 领域规则：语音上行音频契约。
# 只描述 PCM 的格式和边界，不读配置、不读磁盘。

from dataclasses import dataclass


@dataclass(frozen=True)
class PcmClip:
    """一段已解析的 PCM 上行请求：载荷 + 格式声明，与 HTTP 无关。"""
    pcm: bytes
    content_type: str
    sample_rate: int
    channels: int
    sample_width: int


class AudioValidationError(ValueError):
    """客户端上传的音频不符合语音链路契约。"""


def validate_pcm(clip: PcmClip, max_seconds: int) -> int:
    """校验上行 PCM，返回音频时长（毫秒）。"""
    if clip.content_type.split(";", 1)[0].strip().lower() != "audio/pcm":
        raise AudioValidationError("Content-Type 必须是 audio/pcm")
    if clip.sample_rate != 16000:
        raise AudioValidationError("采样率必须是 16000Hz")
    if clip.channels != 1:
        raise AudioValidationError("声道数必须是 1")
    if clip.sample_width != 2:
        raise AudioValidationError("采样宽度必须是 2 字节（16bit）")
    if not clip.pcm:
        raise AudioValidationError("音频内容不能为空")

    frame_width = clip.channels * clip.sample_width
    if len(clip.pcm) % frame_width:
        raise AudioValidationError("PCM 字节数不是完整音频帧的整数倍")
    max_bytes = clip.sample_rate * frame_width * max_seconds
    if len(clip.pcm) > max_bytes:
        raise AudioValidationError(f"音频不能超过 {max_seconds} 秒")
    return len(clip.pcm) * 1000 // (clip.sample_rate * frame_width)
