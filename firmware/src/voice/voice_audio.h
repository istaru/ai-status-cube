#pragma once

#include <stddef.h>
#include <stdint.h>

// 语音 V2' 开发上行：串口输入 v 后录 3 秒 PCM，并以 chunked HTTP 上传 daemon。
// 唤醒模型接入后，requestCapture() 由 microWakeWord 命中事件调用，上传协议不变。
class VoiceAudioCapture {
 public:
  void begin();
  void requestCapture();

 private:
  static void taskEntry(void *context);
  void taskLoop();
  void captureAndUpload();
  bool capture(int16_t *pcm, size_t sampleCount);
  bool upload(const int16_t *pcm, size_t sampleCount);

  volatile bool requested_ = false;
  volatile bool busy_ = false;
};
