#pragma once

#include <stddef.h>
#include <stdint.h>

// 把模型输出的瞬时置信度变成稳定的唤醒事件。
// 模型只负责给出 0~255 的概率，门控负责去抖、滑动平均和冷却。
class WakeDetectionGate {
 public:
  WakeDetectionGate(uint8_t cutoff, size_t windowSize, uint32_t cooldownMs);

  bool update(uint8_t probability, uint32_t nowMs);
  void reset();

 private:
  static constexpr size_t kMaxWindowSize = 16;

  uint8_t cutoff_;
  size_t windowSize_;
  uint32_t cooldownMs_;
  uint8_t probabilities_[kMaxWindowSize] = {};
  size_t count_ = 0;
  size_t next_ = 0;
  uint32_t lastDetectionMs_ = 0;
  bool hasDetected_ = false;
};
