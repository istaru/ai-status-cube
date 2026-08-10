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
  void requestPrompt();
  void requestWakeTest();
  bool requestSpeakerTest(const char *commandId);
  void stopSpeakerTest();
  bool speakerTestPlaying() const { return speakerTestPlaying_; }
  bool takeSpeakerTestFinished(bool &stopped);

  // 由主循环消费，避免语音任务直接操作 LVGL。
  bool takeWakeEvent();

 private:
  static void taskEntry(void *context);
  void taskLoop();
  void handleWake(bool forced);
  void playWakePrompt();
  void playSpeakerTest();
  void captureAndUpload();
  void listenForWake();
  // 返回实际录到的帧数；静音 700ms 提前收尾，满 8 秒强制截断，读取失败返回 0。
  size_t capture(int16_t *pcm, size_t maxSamples);
  bool upload(const int16_t *pcm, size_t sampleCount);

  volatile bool requested_ = false;
  volatile bool promptRequested_ = false;
  volatile bool wakeTestRequested_ = false;
  volatile bool speakerTestRequested_ = false;
  volatile bool speakerTestStopRequested_ = false;
  volatile bool busy_ = false;
  volatile bool speakerTestPlaying_ = false;
  volatile bool speakerTestFinished_ = false;
  volatile bool speakerTestStopped_ = false;
  volatile bool wakeEvent_ = false;
  bool micInstalled_ = false;
  bool speakerInstalled_ = false;
  char speakerTestId_[48] = {};
  char lastSpeakerTestId_[48] = {};
  uint32_t lastWakeDebugMs_ = 0;
  VoiceWakeModel wakeModel_;
};
