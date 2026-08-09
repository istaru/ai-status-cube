#pragma once

#include <stddef.h>
#include <stdint.h>

// 按流式模型输入步幅收集连续特征帧；填满一个步幅后才允许执行一次推理。
class VoiceFeatureStride {
 public:
  VoiceFeatureStride(size_t featureCount, size_t stride);
  bool push(const int8_t *feature, int8_t *modelInput);
  void reset();

 private:
  size_t featureCount_;
  size_t stride_;
  size_t currentStep_ = 0;
};
