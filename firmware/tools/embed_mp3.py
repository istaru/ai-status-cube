#!/usr/bin/env python3
"""把本地 MP3 转成固件可直接映射读取的 C 字节数组。"""

from pathlib import Path
import sys


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit("用法：embed_mp3.py 输入.mp3 输出.h")

    source = Path(sys.argv[1]).expanduser()
    target = Path(sys.argv[2])
    data = source.read_bytes()
    target.parent.mkdir(parents=True, exist_ok=True)

    with target.open("w", encoding="utf-8") as output:
        output.write("#pragma once\n#include <Arduino.h>\n\n")
        output.write("const uint8_t yoy_song_mp3[] PROGMEM = {\n")
        for offset in range(0, len(data), 16):
            chunk = data[offset : offset + 16]
            output.write("  ")
            output.write(", ".join(f"0x{byte:02x}" for byte in chunk))
            output.write(",\n")
        output.write("};\n")
        output.write(f"constexpr size_t yoy_song_mp3_len = {len(data)};\n")


if __name__ == "__main__":
    main()
