#pragma once

#include <stddef.h>
#include <stdint.h>

// 阶段 2：网络与数据对等期间，语音链路尚未搬入（阶段 3 才接 voice_audio）。
// 提供与原固件 voice/voice_audio.h 同名同签名的空实现，main.cpp 原样引用即可，
// 阶段 3 直接用原固件真实现覆盖本文件。
class VoiceAudioCapture {
 public:
  void begin();
  void requestCapture();
  void requestPrompt();
  void requestWakeTest();
  bool requestSpeakerTest(const char *commandId);
  void stopSpeakerTest();
  bool speakerTestPlaying() const { return false; }
  bool takeSpeakerTestFinished(bool &stopped);
  bool takeWakeEvent();
};
