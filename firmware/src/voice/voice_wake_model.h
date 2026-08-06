#pragma once

#include <stddef.h>
#include <stdint.h>

#include "voice_wake_gate.h"

// microWakeWord 的端侧推理器：16kHz/16bit/单声道 PCM → 40 维前端特征 →
// streaming TFLite Micro 模型。模型输出只在这里转换成 0~255 概率，外部不依赖 TFLM。
class VoiceWakeModel {
 public:
  bool begin();
  void reset();
  bool feed(const int16_t *samples, size_t sampleCount, uint32_t nowMs);
  bool ready() const { return ready_; }
  uint8_t lastProbability() const { return lastProbability_; }

 private:
  static constexpr size_t kFeatureCount = 40;
  static constexpr size_t kFeatureHistory = 3;
  int8_t features_[kFeatureHistory * kFeatureCount] = {};
  WakeDetectionGate gate_{247, 5, 1500};
  bool ready_ = false;
  uint8_t lastProbability_ = 0;
};
