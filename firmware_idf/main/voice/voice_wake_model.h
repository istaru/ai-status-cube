#pragma once

#include <stddef.h>
#include <stdint.h>

#include "voice_wake_gate.h"

// microWakeWord 的端侧推理器：16kHz/16bit/单声道 PCM → 40 维前端特征 →
// streaming TFLite Micro 模型。模型输出只在这里转换成 0~255 概率，外部不依赖 TFLM。
class VoiceWakeModel {
 public:
  VoiceWakeModel();
  bool begin();
  void reset();
  bool feed(const int16_t *samples, size_t sampleCount, uint32_t nowMs);
  bool ready() const { return ready_; }
  uint8_t lastProbability() const { return lastProbability_; }
  uint8_t probabilityCutoff() const;

  // 诊断：最近一帧前端特征能量（40 通道原始输出之和）。说话时若 rms 正常而
  // 该值长期为 0，说明前端/噪声抑制把信号压掉了；若该值正常而 probability
  // 上不去，则是流式模型状态漂移。msSinceReset 用于观察状态老化时长。
  uint32_t lastFeatureEnergy() const;
  uint32_t resetCount() const;
  uint32_t msSinceReset() const;

 private:
  WakeDetectionGate gate_;
  bool ready_ = false;
  uint8_t lastProbability_ = 0;
};
