#pragma once

#include <stddef.h>
#include <stdint.h>

#include "voice_wake_model.h"

// 语音采集、端侧 microWakeWord 唤醒和 PCM 上行。
// 串口输入 v 仍保留为硬件验收/无模型兜底入口，正式路径由模型命中触发同一段录音上传。
class VoiceAudioCapture {
 public:
  void begin();
  void requestCapture();

 private:
  static void taskEntry(void *context);
  void taskLoop();
  void captureAndUpload();
  void listenForWake();
  bool capture(int16_t *pcm, size_t sampleCount);
  bool upload(const int16_t *pcm, size_t sampleCount);

  volatile bool requested_ = false;
  volatile bool busy_ = false;
  bool micInstalled_ = false;
  VoiceWakeModel wakeModel_;
};
