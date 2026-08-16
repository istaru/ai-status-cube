#include "voice_wake_gate.h"

#include <stddef.h>

WakeDetectionGate::WakeDetectionGate(uint8_t cutoff, size_t windowSize,
                                     uint32_t cooldownMs)
    : cutoff_(cutoff),
      windowSize_(windowSize > kMaxWindowSize ? kMaxWindowSize : windowSize),
      cooldownMs_(cooldownMs) {
  if (windowSize_ == 0) windowSize_ = 1;
}

bool WakeDetectionGate::update(uint8_t probability, uint32_t nowMs) {
  probabilities_[next_] = probability;
  next_ = (next_ + 1) % windowSize_;
  if (count_ < windowSize_) ++count_;

  if (count_ < windowSize_) return false;

  uint32_t total = 0;
  for (size_t i = 0; i < count_; ++i) total += probabilities_[i];
  const uint8_t average = static_cast<uint8_t>(total / count_);
  if (average < cutoff_) return false;

  if (hasDetected_ && static_cast<uint32_t>(nowMs - lastDetectionMs_) < cooldownMs_) {
    return false;
  }

  hasDetected_ = true;
  lastDetectionMs_ = nowMs;
  return true;
}

void WakeDetectionGate::reset() {
  count_ = 0;
  next_ = 0;
  lastDetectionMs_ = 0;
  hasDetected_ = false;
  for (size_t i = 0; i < kMaxWindowSize; ++i) probabilities_[i] = 0;
}
