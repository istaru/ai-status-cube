#include "voice_wake_model.h"

#include <Arduino.h>
#include <string.h>

#include "tensorflow/lite/experimental/microfrontend/lib/frontend.h"
#include "tensorflow/lite/experimental/microfrontend/lib/frontend_util.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_resource_variable.h"
#include "tensorflow/lite/schema/schema_generated.h"

#include "generated/nihaoyouyi_model.h"
#include "voice_feature_stride.h"

namespace {
constexpr int kSampleRate = 16000;
constexpr size_t kFeatureStepMs = kNihaoyouyiFeatureStepMs;
constexpr size_t kTensorArenaSize = kNihaoyouyiTensorArenaSize;
constexpr size_t kResourceVariableCount = 6;

int8_t featureToInt8(uint16_t feature) {
  // 与 microWakeWord/ESPHome 的训练前端保持一致：前端 0~670 → int8 -128~127。
  constexpr int32_t kValueScale = 256;
  constexpr int32_t kValueDiv = 666;
  int32_t value = ((static_cast<int32_t>(feature) * kValueScale) + (kValueDiv / 2)) /
                  kValueDiv;
  value -= 128;
  if (value < -128) value = -128;
  if (value > 127) value = 127;
  return static_cast<int8_t>(value);
}

void configureFrontend(FrontendConfig *config) {
  FrontendFillConfigWithDefaults(config);
  config->window.size_ms = 30;
  config->window.step_size_ms = kFeatureStepMs;
  config->filterbank.num_channels = 40;
  config->filterbank.lower_band_limit = 125.0f;
  config->filterbank.upper_band_limit = 7500.0f;
  config->noise_reduction.smoothing_bits = 10;
  config->noise_reduction.even_smoothing = 0.025f;
  config->noise_reduction.odd_smoothing = 0.06f;
  config->noise_reduction.min_signal_remaining = 0.05f;
  config->pcan_gain_control.enable_pcan = true;
  config->pcan_gain_control.strength = 0.95f;
  config->pcan_gain_control.offset = 80.0f;
  config->pcan_gain_control.gain_bits = 21;
  config->log_scale.enable_log = true;
  config->log_scale.scale_shift = 6;
}
}  // namespace

class VoiceWakeRuntime {
 public:
  uint8_t lastProbability() const { return lastProbability_; }
  uint32_t lastFeatureEnergy() const { return lastFeatureEnergy_; }
  uint32_t resetCount() const { return resetCount_; }
  uint32_t msSinceReset() const { return millis() - lastResetMs_; }

  bool begin() {
    model_ = tflite::GetModel(kNihaoyouyiModel);
    if (model_ == nullptr || model_->version() != TFLITE_SCHEMA_VERSION) {
      Serial.println("[wake] TFLite 模型版本不匹配");
      return false;
    }

    arena_ = static_cast<uint8_t *>(ps_malloc(kTensorArenaSize));
    if (arena_ == nullptr) {
      Serial.println("[wake] TFLM tensor arena 分配失败");
      return false;
    }

    resolver_.AddCallOnce();
    resolver_.AddVarHandle();
    resolver_.AddReshape();
    resolver_.AddReadVariable();
    resolver_.AddConcatenation();
    resolver_.AddStridedSlice();
    resolver_.AddAssignVariable();
    resolver_.AddConv2D();
    resolver_.AddDepthwiseConv2D();
    resolver_.AddSplitV();
    resolver_.AddFullyConnected();
    resolver_.AddLogistic();
    resolver_.AddQuantize();

    allocator_ = tflite::MicroAllocator::Create(arena_, kTensorArenaSize);
    if (allocator_ == nullptr) {
      Serial.println("[wake] TFLM allocator 创建失败");
      return false;
    }
    resources_ = tflite::MicroResourceVariables::Create(allocator_, kResourceVariableCount);
    if (resources_ == nullptr) {
      Serial.println("[wake] TFLM resource variables 创建失败");
      return false;
    }
    interpreter_ = new tflite::MicroInterpreter(model_, resolver_, allocator_, resources_);
    if (interpreter_ == nullptr || interpreter_->AllocateTensors() != kTfLiteOk) {
      Serial.println("[wake] TFLM AllocateTensors 失败");
      return false;
    }

    input_ = interpreter_->input(0);
    output_ = interpreter_->output(0);
    if (input_ == nullptr || output_ == nullptr || input_->type != kTfLiteInt8 ||
        output_->type != kTfLiteUInt8 || input_->bytes != 120) {
      Serial.printf("[wake] 模型张量不符合预期：input type=%d bytes=%u output type=%d\n",
                    input_ == nullptr ? -1 : input_->type,
                    input_ == nullptr ? 0U : static_cast<unsigned>(input_->bytes),
                    output_ == nullptr ? -1 : output_->type);
      return false;
    }

    FrontendConfig config = {};
    configureFrontend(&config);
    if (!FrontendPopulateState(&config, &frontend_, kSampleRate)) {
      Serial.println("[wake] 音频特征前端初始化失败");
      return false;
    }
    FrontendReset(&frontend_);
    memset(input_->data.int8, -128, input_->bytes);
    lastResetMs_ = millis();
    resetCount_ = 0;
    Serial.printf("[wake] microWakeWord 已就绪：%s，arena=%u bytes\n", kNihaoyouyiWakeWord, static_cast<unsigned>(interpreter_->arena_used_bytes()));
    return true;
  }

  bool feedFeature(const uint16_t *feature, uint32_t nowMs, WakeDetectionGate *gate) {
    // 特征能量=40 通道原始输出之和，留给 [wake-debug] 判别前端 vs 模型段
    uint32_t energy = 0;
    int8_t quantizedFeature[40];
    for (size_t i = 0; i < 40; ++i) {
      energy += feature[i];
      quantizedFeature[i] = featureToInt8(feature[i]);
    }
    lastFeatureEnergy_ = energy;
    if (!stride_.push(quantizedFeature, input_->data.int8)) return false;
    if (interpreter_->Invoke() != kTfLiteOk) {
      Serial.println("[wake] TFLM Invoke 失败");
      return false;
    }
    lastProbability_ = output_->data.uint8[0];
    return gate->update(lastProbability_, nowMs);
  }

  bool process(const int16_t *samples, size_t sampleCount, uint32_t nowMs, WakeDetectionGate *gate) {
    if (!append(samples, sampleCount)) return false;
    bool detected = false;
    while (pendingCount_ >= 160) {
      size_t consumed = 0;
      FrontendOutput output = FrontendProcessSamples(
          &frontend_, pendingSamples_, pendingCount_, &consumed);
      if (consumed == 0 || consumed > pendingCount_) break;
      pendingCount_ -= consumed;
      memmove(pendingSamples_, pendingSamples_ + consumed,
              pendingCount_ * sizeof(int16_t));
      if (output.size == 40 && feedFeature(output.values, nowMs, gate)) {
        detected = true;
      }
    }
    return detected;
  }

  void reset() {
    pendingCount_ = 0;
    stride_.reset();
    FrontendReset(&frontend_);
    lastResetMs_ = millis();
    ++resetCount_;
    if (input_ != nullptr) memset(input_->data.int8, -128, input_->bytes);
    if (interpreter_ != nullptr && interpreter_->Reset() != kTfLiteOk) {
      Serial.println("[wake] TFLM 状态重置失败");
    }
  }

 private:
  static constexpr size_t kPendingSamples = 512;

  bool append(const int16_t *samples, size_t sampleCount) {
    if (sampleCount > kPendingSamples - pendingCount_) {
      Serial.println("[wake] 音频前端缓冲溢出，重置特征窗口");
      pendingCount_ = 0;
      FrontendReset(&frontend_);
    }
    if (sampleCount > kPendingSamples) return false;
    memcpy(pendingSamples_ + pendingCount_, samples, sampleCount * sizeof(int16_t));
    pendingCount_ += sampleCount;
    return true;
  }

  const tflite::Model *model_ = nullptr;
  uint8_t *arena_ = nullptr;
  tflite::MicroMutableOpResolver<16> resolver_;
  tflite::MicroAllocator *allocator_ = nullptr;
  tflite::MicroResourceVariables *resources_ = nullptr;
  tflite::MicroInterpreter *interpreter_ = nullptr;
  TfLiteTensor *input_ = nullptr;
  TfLiteTensor *output_ = nullptr;
  VoiceFeatureStride stride_{40, 3};
  FrontendState frontend_ = {};
  int16_t pendingSamples_[kPendingSamples] = {};
  size_t pendingCount_ = 0;
  uint8_t lastProbability_ = 0;
  uint32_t lastFeatureEnergy_ = 0;
  uint32_t lastResetMs_ = 0;
  uint32_t resetCount_ = 0;
};

static VoiceWakeRuntime runtime;

VoiceWakeModel::VoiceWakeModel() : gate_(kNihaoyouyiProbabilityCutoff, kNihaoyouyiSlidingWindowSize, 1500) {}

bool VoiceWakeModel::begin() {
  reset();
  ready_ = runtime.begin();
  return ready_;
}

void VoiceWakeModel::reset() {
  gate_.reset();
  lastProbability_ = 0;
  if (ready_) runtime.reset();
}

bool VoiceWakeModel::feed(const int16_t *samples, size_t sampleCount, uint32_t nowMs) {
  if (!ready_) return false;
  const bool detected = runtime.process(samples, sampleCount, nowMs, &gate_);
  lastProbability_ = runtime.lastProbability();
  return detected;
}

uint8_t VoiceWakeModel::probabilityCutoff() const { return kNihaoyouyiProbabilityCutoff; }

uint32_t VoiceWakeModel::msSinceReset() const {
  return ready_ ? runtime.msSinceReset() : 0;
}
uint32_t VoiceWakeModel::lastFeatureEnergy() const {
  return ready_ ? runtime.lastFeatureEnergy() : 0;
}
uint32_t VoiceWakeModel::resetCount() const {
  return ready_ ? runtime.resetCount() : 0;
}
