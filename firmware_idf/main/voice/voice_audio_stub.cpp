#include "voice/voice_audio.h"

// 阶段 2 空桩：语音链路未接入，所有操作无副作用。
void VoiceAudioCapture::begin() {}
void VoiceAudioCapture::requestCapture() {}
void VoiceAudioCapture::requestPrompt() {}
void VoiceAudioCapture::requestWakeTest() {}
bool VoiceAudioCapture::requestSpeakerTest(const char *commandId) { return false; }
void VoiceAudioCapture::stopSpeakerTest() {}
bool VoiceAudioCapture::takeSpeakerTestFinished(bool &stopped) { return false; }
bool VoiceAudioCapture::takeWakeEvent() { return false; }
