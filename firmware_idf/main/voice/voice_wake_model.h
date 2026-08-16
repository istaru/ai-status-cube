#pragma once

#include <stddef.h>
#include <stdint.h>

// 阶段 3a 占位：唤醒词（MicroTFLite）阶段 3b 接入；接口与真实现一致，feed 恒 false。
class VoiceWakeModel {
 public:
  VoiceWakeModel() {}
  bool begin() { return false; }
  void reset() {}
  bool feed(const int16_t*, size_t, uint32_t) { return false; }
  bool ready() const { return false; }
  uint8_t lastProbability() const { return 0; }
  uint8_t probabilityCutoff() const { return 0; }
};
