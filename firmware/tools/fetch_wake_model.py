# 编译期准备过渡唤醒模型。
#
# 正式中文模型训练完成后，只需要替换这里的固定 URL、SHA256 和模型元数据；
# 推理接口、音频前端和录音上传链路不需要跟着改。
import hashlib
import os
import urllib.request

Import("env")

project_dir = env["PROJECT_DIR"]
model_url = (
    "https://raw.githubusercontent.com/esphome/micro-wake-word-models/"
    "main/models/v2/okay_nabu.tflite"
)
expected_sha256 = "0689abe1912a95a3318a0d8cb2e67bad0cbcfe3e24dd6e050c75debddfb6f891"
header_path = os.path.join(project_dir, "src", "voice", "generated", "okay_nabu_model.h")


def make_header(model):
    values = ",\n".join(
        "  " + ", ".join("0x%02x" % value for value in model[index : index + 12])
        for index in range(0, len(model), 12)
    )
    return (
        "// 本文件由 tools/fetch_wake_model.py 自动生成，请勿手改。\n"
        "#pragma once\n\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n\n"
        "alignas(16) const unsigned char kOkayNabuModel[] PROGMEM = {\n"
        + values
        + "\n};\n"
        "static constexpr size_t kOkayNabuModelSize = sizeof(kOkayNabuModel);\n"
    )


os.makedirs(os.path.dirname(header_path), exist_ok=True)
model = None
cache_valid = False
if os.path.exists(header_path):
    # 已有生成文件时先校验其内容对应的模型版本；不解析 C 数组，直接用旁车文件避免
    # 编译期间重复下载。模型版本变更时删除该生成文件即可重新获取。
    marker_path = header_path + ".sha256"
    if os.path.exists(marker_path):
        with open(marker_path, "r", encoding="utf-8") as marker:
            if marker.read().strip() == expected_sha256:
                print("[fetch_wake_model] 已使用缓存模型 okay_nabu")
                cache_valid = True

if not cache_valid:
    print("[fetch_wake_model] 下载过渡唤醒模型 okay_nabu")
    with urllib.request.urlopen(model_url, timeout=30) as response:
        model = response.read()
    actual_sha256 = hashlib.sha256(model).hexdigest()
    if actual_sha256 != expected_sha256:
        raise SystemExit(
            "唤醒模型 SHA256 不匹配：期望 %s，实际 %s"
            % (expected_sha256, actual_sha256)
        )

    with open(header_path, "w", encoding="utf-8") as header:
        header.write(make_header(model))
    with open(header_path + ".sha256", "w", encoding="utf-8") as marker:
        marker.write(expected_sha256 + "\n")
    print("[fetch_wake_model] 已生成 %s（%d 字节）" % (header_path, len(model)))
