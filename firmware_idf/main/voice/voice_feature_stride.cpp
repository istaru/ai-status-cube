#include "voice_feature_stride.h"

#include <string.h>

VoiceFeatureStride::VoiceFeatureStride(size_t featureCount, size_t stride)
    : featureCount_(featureCount), stride_(stride == 0 ? 1 : stride) {}

bool VoiceFeatureStride::push(const int8_t *feature, int8_t *modelInput) {
  memcpy(modelInput + featureCount_ * currentStep_, feature, featureCount_);
  ++currentStep_;
  if (currentStep_ < stride_) return false;
  currentStep_ = 0;
  return true;
}

void VoiceFeatureStride::reset() { currentStep_ = 0; }
