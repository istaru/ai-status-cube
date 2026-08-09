# 编译期读取本地中文唤醒模型，并生成 TFLite Micro 可直接包含的 C++ 头文件。
import hashlib
import json
import os

Import("env")

project_dir = env["PROJECT_DIR"]
manifest_path = os.path.abspath(
    os.path.join(project_dir, "..", "daemon", "wake_word", "nihaoyouyi.json")
)
expected_sha256 = "84074020aa0793dc84148592d4787e6e404612780f072cbfb66fed9b02d11fdd"
header_path = os.path.join(
    project_dir, "src", "voice", "generated", "nihaoyouyi_model.h"
)


def load_manifest():
    if not os.path.isfile(manifest_path):
        raise SystemExit("找不到唤醒词清单：%s" % manifest_path)
    with open(manifest_path, "r", encoding="utf-8") as manifest_file:
        manifest = json.load(manifest_file)

    if manifest.get("type") != "micro" or manifest.get("version") != 2:
        raise SystemExit("唤醒词清单必须是 micro version 2")
    if manifest.get("wake_word") != "你好佑伊":
        raise SystemExit("唤醒词清单中的 wake_word 不是“你好佑伊”")

    model_name = manifest.get("model")
    if not isinstance(model_name, str) or model_name != os.path.basename(model_name):
        raise SystemExit("唤醒词清单中的 model 必须是同目录文件名")
    model_path = os.path.join(os.path.dirname(manifest_path), model_name)
    if not os.path.isfile(model_path):
        raise SystemExit("找不到唤醒模型：%s" % model_path)

    micro = manifest.get("micro")
    if not isinstance(micro, dict):
        raise SystemExit("唤醒词清单缺少 micro 配置")
    probability_cutoff = micro.get("probability_cutoff")
    feature_step_size = micro.get("feature_step_size")
    sliding_window_size = micro.get("sliding_window_size")
    tensor_arena_size = micro.get("tensor_arena_size")
    if not isinstance(probability_cutoff, (int, float)) or not 0 < probability_cutoff <= 1:
        raise SystemExit("probability_cutoff 必须在 0 到 1 之间")
    if feature_step_size != 10:
        raise SystemExit("当前音频前端只支持 feature_step_size=10")
    if not isinstance(sliding_window_size, int) or sliding_window_size <= 0:
        raise SystemExit("sliding_window_size 必须是正整数")
    if not isinstance(tensor_arena_size, int) or tensor_arena_size <= 0:
        raise SystemExit("tensor_arena_size 必须是正整数")

    return {
        "model_path": model_path,
        "probability_cutoff": int(probability_cutoff * 255 + 0.5),
        "feature_step_size": feature_step_size,
        "sliding_window_size": sliding_window_size,
        "tensor_arena_size": tensor_arena_size,
    }


def make_header(model, settings):
    values = ",\n".join(
        "  " + ", ".join("0x%02x" % value for value in model[index : index + 12])
        for index in range(0, len(model), 12)
    )
    return (
        "// 本文件由 tools/fetch_wake_model.py 自动生成，请勿手改。\n"
        "#pragma once\n\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n\n"
        "static constexpr char kNihaoyouyiWakeWord[] = \"你好佑伊\";\n"
        "static constexpr uint8_t kNihaoyouyiProbabilityCutoff = %d;\n"
        "static constexpr size_t kNihaoyouyiFeatureStepMs = %d;\n"
        "static constexpr size_t kNihaoyouyiSlidingWindowSize = %d;\n"
        "static constexpr size_t kNihaoyouyiTensorArenaSize = %d;\n\n"
        "alignas(16) const unsigned char kNihaoyouyiModel[] PROGMEM = {\n"
        % (
            settings["probability_cutoff"],
            settings["feature_step_size"],
            settings["sliding_window_size"],
            settings["tensor_arena_size"],
        )
        + values
        + "\n};\n"
        "static constexpr size_t kNihaoyouyiModelSize = sizeof(kNihaoyouyiModel);\n"
    )


settings = load_manifest()
with open(settings["model_path"], "rb") as model_file:
    model = model_file.read()
actual_sha256 = hashlib.sha256(model).hexdigest()
if actual_sha256 != expected_sha256:
    raise SystemExit(
        "唤醒模型 SHA256 不匹配：期望 %s，实际 %s"
        % (expected_sha256, actual_sha256)
    )

generated_header = make_header(model, settings)
os.makedirs(os.path.dirname(header_path), exist_ok=True)
if os.path.isfile(header_path):
    with open(header_path, "r", encoding="utf-8") as existing_header:
        if existing_header.read() == generated_header:
            print("[fetch_wake_model] 已使用本地缓存模型：你好佑伊")
        else:
            with open(header_path, "w", encoding="utf-8") as header:
                header.write(generated_header)
            print("[fetch_wake_model] 已更新模型头文件：%s" % header_path)
else:
    with open(header_path, "w", encoding="utf-8") as header:
        header.write(generated_header)
    print("[fetch_wake_model] 已生成模型头文件：%s" % header_path)
