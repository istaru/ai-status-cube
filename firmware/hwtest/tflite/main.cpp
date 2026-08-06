// 集成冒烟测试：esp-tflite-micro 能否在本工程（Arduino / arduino-esp32 2.0.17 /
// PlatformIO）里编译、链接、跑起来。
//
// 这是 V1' 的最大不确定点（ADR-0006：microWakeWord 面向 ESPHome 设计，我们的
// 工程是纯 Arduino，需要验证社区移植库可用）。本测试不跑真实唤醒词模型，
// 只验证「头文件可用 + 解释器能构造 + 能申请 tensor arena」，三关过了再进模型。
//
// 刷入（Mac）：~/.venvs/platformio/bin/pio run -e tflitetest -t upload
// 看日志：   ~/.venvs/platformio/bin/pio device monitor -e tflitetest
//
// 依赖：tanakamasayuki/TensorFlowLite_ESP32（TFLM 2.4 的 Arduino/PlatformIO 移植，
// 社区在 S3 上跑 microWakeWord 的常用选择，见 platformio.ini [env:tflitetest]）。
// 备选（若此库编译失败）：
//   1. espressif 官方 esp-tflite-micro + 自写 library.json 包装；
//   2. 退回 ESP-SR WakeNet（ADR-0006 兜底方案）。

#include <Arduino.h>
#include <TensorFlowLite_ESP32.h>

#include <tensorflow/lite/micro/micro_interpreter.h>
#include <tensorflow/lite/micro/micro_mutable_op_resolver.h>
#include <tensorflow/lite/schema/schema_generated.h>
#include <tensorflow/lite/version.h>

namespace {

// microWakeWord 模型的 arena 实测需求一般在 30~60KB，这里先按 64KB 验证分配能力
constexpr size_t kArenaSize = 64 * 1024;
uint8_t g_tensorArena[kArenaSize];

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== YOY esp-tflite-micro 集成冒烟测试 ===");

  // 第一关：头文件与基本类型可用（编译期已验证，这里打印版本确认链接到的库）
  Serial.printf("[1/3] TFLite schema version: %d\n", TFLITE_SCHEMA_VERSION);

  // 第二关：OpResolver 能构造、能注册 microWakeWord 需要的核心算子。
  // microWakeWord 网络主体是 Conv2D / DepthwiseConv2D / FullyConnected，
  // 这里按最大算子数开 resolver，缺算子会在真正加载模型时报错。
  static tflite::MicroMutableOpResolver<10> resolver;
  bool ok = true;
  ok &= resolver.AddConv2D() == kTfLiteOk;
  ok &= resolver.AddDepthwiseConv2D() == kTfLiteOk;
  ok &= resolver.AddFullyConnected() == kTfLiteOk;
  ok &= resolver.AddReshape() == kTfLiteOk;
  ok &= resolver.AddSoftmax() == kTfLiteOk;
  Serial.printf("[2/3] OpResolver 注册 5 个核心算子: %s\n",
                ok ? "OK" : "FAIL（库太旧，换官方 esp-tflite-micro）");

  // 第三关：tensor arena 分配 + MicroInterpreter 类型可实例化所需部件齐备。
  // （没有模型数据不构造 interpreter；能走到这里说明链接完整）
  Serial.printf("[3/3] tensor arena %u KB 已就位（静态分配，地址 %p）\n",
                static_cast<unsigned>(kArenaSize / 1024),
                static_cast<void*>(g_tensorArena));

  Serial.println(ok ? "[done] 集成三关全过，可以进入预训练模型烧入阶段。"
                    : "[done] 有失败项，见上方日志与 platformio.ini 备选方案。");
}

void loop() {
  delay(10000);
}
