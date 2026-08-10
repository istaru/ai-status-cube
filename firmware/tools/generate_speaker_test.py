#!/usr/bin/env python3
"""生成固定喇叭诊断音：300ms 预热静音、约 29.5 秒旋律、200ms 收尾静音。"""

import math
import sys
from pathlib import Path


SAMPLE_RATE = 16000
DURATION_SECONDS = 30
PRE_ROLL_SECONDS = 0.3
TAIL_SECONDS = 0.2


def note_frequency(midi: int) -> float:
    return 440.0 * 2 ** ((midi - 69) / 12)


def note_value(time: float, start: float, length: float, midi: int) -> float:
    if time < start or time >= start + length:
        return 0.0
    elapsed = time - start
    attack = min(1.0, elapsed / 0.012)
    release = min(1.0, (start + length - time) / 0.08)
    envelope = attack * release * math.exp(-elapsed / 0.9)
    frequency = note_frequency(midi)
    phase = 2 * math.pi * frequency * elapsed
    return envelope * (math.sin(phase) + 0.32 * math.sin(phase * 2)
                       + 0.12 * math.sin(phase * 3))


def sample_at(time: float) -> float:
    if time < PRE_ROLL_SECONDS or time >= DURATION_SECONDS - TAIL_SECONDS:
        return 0.0
    music_time = time - PRE_ROLL_SECONDS
    chord_index = int(music_time / 2.3) % 4
    chords = ((48, 52, 55), (45, 48, 52), (41, 45, 48), (43, 47, 50))
    pad = sum(math.sin(2 * math.pi * note_frequency(note) * music_time)
              for note in chords[chord_index])
    pad *= 0.035 * (0.7 + 0.3 * math.sin(2 * math.pi * music_time / 4.6))

    melody = (60, 64, 67, 72, 67, 64, 62, 65, 69, 74, 69, 65,
              60, 64, 67, 71, 67, 64, 62, 65, 69, 72, 69, 65,
              60)
    note_index = int(music_time / 0.4)
    melody_value = 0.0
    melody_value = note_value(music_time, note_index * 0.4, 0.38,
                               melody[note_index % len(melody)]) * 0.16
    answer = pad + melody_value
    return max(-0.42, min(0.42, answer))


def generate() -> list[int]:
    return [int(sample_at(index / SAMPLE_RATE) * 32767)
            for index in range(int(SAMPLE_RATE * DURATION_SECONDS))]


def write_header(target: Path, samples: list[int]) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    with target.open("w", encoding="utf-8") as output:
        output.write("#pragma once\n\n#include <stdint.h>\n\n")
        output.write("// 固定喇叭诊断音：16kHz、16bit、单声道、30秒（音乐约29.5秒）。\n")
        output.write("static const int16_t yoy_speaker_test_pcm[] = {\n")
        for offset in range(0, len(samples), 16):
            values = ", ".join(str(value) for value in samples[offset:offset + 16])
            output.write(f"  {values},\n")
        output.write("};\n")
        output.write("static const uint32_t yoy_speaker_test_pcm_len = "
                     "sizeof(yoy_speaker_test_pcm);\n")


if __name__ == "__main__":
    output_path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
        "firmware/src/voice/speaker_test_data.h")
    write_header(output_path, generate())
