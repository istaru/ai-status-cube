#!/usr/bin/env python3
"""记录并校验写入 voice_data 分区的 ESP-TTS voice set。"""

import argparse
import hashlib
import json
import re
from pathlib import Path

TAG = "verify_voice_data"
VOICE_DATA_PARTITION_BYTES = 3892 * 1024
CONTRACT_PATH = Path(__file__).resolve().parents[1] / "main" / "voice_data_contract.h"


def sha256(path: Path) -> str:
    """返回输入文件的 SHA-256。"""
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def build_lock(source: Path, voice_set: str) -> dict[str, object]:
    """构造可复现 voice-data 写入所需的锁定记录。"""
    size_bytes = source.stat().st_size
    if size_bytes == 0:
        raise ValueError("voice_data 输入为空，不能作为 ESP-TTS 语音集")
    if size_bytes > VOICE_DATA_PARTITION_BYTES:
        raise ValueError(
            f"voice_data 大小 {size_bytes} 超过分区 {VOICE_DATA_PARTITION_BYTES}"
        )
    return {
        "format": 1,
        "component": "espressif/esp-sr",
        "component_version": "2.5.0",
        "voice_set": voice_set,
        "source_file": source.name,
        "size_bytes": size_bytes,
        "sha256": sha256(source),
        "partition": {
            "label": "voice_data",
            "type": "data",
            "subtype": "fat",
            "size_bytes": VOICE_DATA_PARTITION_BYTES,
        },
    }


def read_contract(contract: Path) -> tuple[int, str]:
    """读取固件运行时使用的 voice-data 大小与哈希契约。"""
    if not contract.is_file():
        raise ValueError(f"C 资源契约不存在: {contract}")
    content = contract.read_text(encoding="utf-8")
    size_match = re.search(
        r"#define\s+VOICE_DATA_LOCK_SIZE_BYTES\s+UINT32_C\((\d+)\)", content
    )
    hash_match = re.search(
        r'#define\s+VOICE_DATA_LOCK_SHA256_HEX\s+\\?\s*"([0-9a-f]{64})"',
        content,
    )
    if size_match is None or hash_match is None:
        raise ValueError(f"C 资源契约格式无效: {contract}")
    return int(size_match.group(1)), hash_match.group(1)


def verify_contract(expected: dict[str, object], contract: Path) -> None:
    """确认固件运行时契约与 JSON 锁文件来源一致。"""
    size_bytes, digest = read_contract(contract)
    if size_bytes != expected["size_bytes"] or digest != expected["sha256"]:
        raise ValueError("C 资源契约与 voice_data 锁定元数据不一致")


def main() -> int:
    """校验语音集、JSON 锁文件和 C 运行时资源契约。"""
    parser = argparse.ArgumentParser(description="校验 ESP-TTS voice_data 制品")
    parser.add_argument("--input", type=Path, required=True, help="官方 voice-data 二进制")
    parser.add_argument("--voice-set", required=True, help="官方 voice set 名称")
    parser.add_argument("--lock", type=Path, required=True, help="提交到仓库的锁文件路径")
    parser.add_argument(
        "--contract",
        type=Path,
        default=CONTRACT_PATH,
        help="固件运行时使用的 C 资源契约路径",
    )
    parser.add_argument(
        "--write-lock", action="store_true", help="生成或更新锁文件；默认只校验"
    )
    args = parser.parse_args()

    print(f"[{TAG}] 输入校验开始: {args.input}")
    if not args.input.is_file():
        print(f"[{TAG}] 输入校验失败: 找不到语音集文件")
        return 1

    try:
        expected = build_lock(args.input, args.voice_set)
        verify_contract(expected, args.contract)
    except (OSError, ValueError) as error:
        print(f"[{TAG}] 输入校验失败: {error}")
        return 1

    if args.write_lock:
        args.lock.write_text(
            json.dumps(expected, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )
        print(f"[{TAG}] 锁文件已生成: {args.lock}")
        return 0

    if not args.lock.is_file():
        print(f"[{TAG}] 输入校验失败: 锁文件不存在，请先使用 --write-lock")
        return 1

    actual = json.loads(args.lock.read_text(encoding="utf-8"))
    if actual != expected:
        print(f"[{TAG}] 输入校验失败: 语音集与锁文件不一致")
        return 1

    print(
        f"[{TAG}] 输入校验完成: sha256={expected['sha256']} contract={args.contract}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
