#include "voice_audio.h"

#include <WiFi.h>
#include <driver/i2s.h>
#include <freertos/task.h>
#include <math.h>
#include <string.h>

#include "network/aicube_network.h"
#include "speaker_test_data.h"
#include "tts/tts_playback_idf.h"
#include "voice_prompt_data.h"

namespace {
constexpr i2s_port_t kMicPort = I2S_NUM_0;
constexpr i2s_port_t kSpeakerPort = I2S_NUM_1;
constexpr int kPinMicSck = 4;
constexpr int kPinMicWs = 5;
constexpr int kPinMicSd = 6;
constexpr int kPinSpeakerBclk = 15;
constexpr int kPinSpeakerLrc = 16;
constexpr int kPinSpeakerDin = 17;
constexpr int kSampleRate = 16000;
// 录音截断策略（技术方案-语音链路.md）：静音持续 700ms 提前收尾，满 8 秒强制截断，
// 与 daemon 侧 AUDIO_MAX_SECONDS=8 的契约对齐。
constexpr uint32_t kMaxRecordSeconds = 8;
constexpr size_t kMaxRecordSamples = kSampleRate * kMaxRecordSeconds;
constexpr uint32_t kSilenceCutoffMs = 700;
// 静音判定阈值（int16 RMS）。取值待真机按麦克风底噪调，先给保守值。
constexpr uint32_t kSilenceRmsThreshold = 500;
constexpr size_t kReadFrames = 256;
constexpr int kShiftBits = 11;
constexpr uint16_t kDaemonAudioPort = 8463;
constexpr size_t kUploadChunkBytes = 1024;

int16_t convertSample(int32_t raw) {
  int32_t value = raw >> kShiftBits;
  if (value > 32767) value = 32767;
  if (value < -32768) value = -32768;
  return static_cast<int16_t>(value);
}

bool installMic() {
  i2s_config_t config = {};
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
  config.sample_rate = kSampleRate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 8;
  config.dma_buf_len = kReadFrames;
  config.use_apll = false;

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kPinMicSck;
  pins.ws_io_num = kPinMicWs;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = kPinMicSd;

  esp_err_t error = i2s_driver_install(kMicPort, &config, 0, nullptr);
  if (error != ESP_OK) {
    Serial.printf("[voice] I2S0 driver_install 失败: %s\n", esp_err_to_name(error));
    return false;
  }
  error = i2s_set_pin(kMicPort, &pins);
  if (error != ESP_OK) {
    Serial.printf("[voice] I2S0 set_pin 失败: %s\n", esp_err_to_name(error));
    i2s_driver_uninstall(kMicPort);
    return false;
  }
  return true;
}

bool installSpeaker() {
  i2s_config_t config = {};
  config.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  config.sample_rate = kSampleRate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  config.dma_buf_count = 8;
  config.dma_buf_len = kReadFrames;
  config.use_apll = false;
  config.tx_desc_auto_clear = true;

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kPinSpeakerBclk;
  pins.ws_io_num = kPinSpeakerLrc;
  pins.data_out_num = kPinSpeakerDin;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  esp_err_t error = i2s_driver_install(kSpeakerPort, &config, 0, nullptr);
  if (error != ESP_OK) {
    Serial.printf("[voice] I2S1 功放 driver_install 失败: %s\n",
                  esp_err_to_name(error));
    return false;
  }
  error = i2s_set_pin(kSpeakerPort, &pins);
  if (error != ESP_OK) {
    Serial.printf("[voice] I2S1 功放 set_pin 失败: %s\n",
                  esp_err_to_name(error));
    i2s_driver_uninstall(kSpeakerPort);
    return false;
  }
  i2s_zero_dma_buffer(kSpeakerPort);
  return true;
}
}  // namespace

void VoiceAudioCapture::begin() {
  micInstalled_ = installMic();
  if (!micInstalled_) {
    Serial.println("[voice] 麦克风初始化失败，语音功能不可用");
    return;
  }
  speakerInstalled_ = installSpeaker();
  const bool wakeReady = wakeModel_.begin();
  xTaskCreatePinnedToCore(taskEntry, "voice-audio", 8192, this, 1, nullptr, 0);
  Serial.printf("[voice] 音频监听已就绪；microWakeWord=%s；提示音=%s；串口 v=录音，p=提示音，w=强制唤醒\n",
                wakeReady ? "已启用" : "未启用",
                speakerInstalled_ ? "已启用" : "未启用");
}

void VoiceAudioCapture::requestCapture() {
  if (busy_) {
    Serial.println("[voice] 正在录音或上传，请稍候");
    return;
  }
  requested_ = true;
}

void VoiceAudioCapture::requestPrompt() {
  if (busy_) {
    Serial.println("[voice] 正在播放或录音，请稍候");
    return;
  }
  promptRequested_ = true;
}

void VoiceAudioCapture::requestWakeTest() {
  if (busy_) {
    Serial.println("[voice] 正在播放或录音，请稍候");
    return;
  }
  wakeTestRequested_ = true;
}

bool VoiceAudioCapture::takeWakeEvent() {
  const bool event = wakeEvent_;
  wakeEvent_ = false;
  return event;
}

void VoiceAudioCapture::taskEntry(void *context) {
  static_cast<VoiceAudioCapture *>(context)->taskLoop();
}

void VoiceAudioCapture::taskLoop() {
  while (true) {
    if (promptRequested_ && !busy_) {
      promptRequested_ = false;
      busy_ = true;
      playWakePrompt();
      busy_ = false;
    } else if (wakeTestRequested_ && !busy_) {
      wakeTestRequested_ = false;
      busy_ = true;
      handleWake(true);
      busy_ = false;
    } else if (ttsRequested_ && !busy_) {
      // 回答播报优先于喇叭测试音；local 拷贝防主循环覆写 ttsText_ 撕裂
      ttsRequested_ = false;
      busy_ = true;
      char local[sizeof(ttsText_)];
      memcpy(local, ttsText_, sizeof(ttsText_));
      playTts(local);
      busy_ = false;
      Serial.printf("[tts] stack_high_water=%u\n",
                    static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
    } else if (speakerTestRequested_ && !busy_) {
      speakerTestRequested_ = false;
      busy_ = true;
      playSpeakerTest();
      busy_ = false;
    } else if (requested_ && !busy_) {
      requested_ = false;
      busy_ = true;
      captureAndUpload();
      busy_ = false;
    } else if (!busy_ && micInstalled_) {
      listenForWake();
    }
    if (!busy_) vTaskDelay(pdMS_TO_TICKS(2));
  }
}

bool VoiceAudioCapture::requestSpeakerTest(const char *commandId) {
  if (!commandId || !commandId[0]) {
    Serial.println("[speaker-test] 指令 ID 为空，拒绝播放");
    return false;
  }
  if (!strcmp(commandId, lastSpeakerTestId_) || !strcmp(commandId, speakerTestId_)) return false;
  snprintf(speakerTestId_, sizeof(speakerTestId_), "%s", commandId);
  snprintf(lastSpeakerTestId_, sizeof(lastSpeakerTestId_), "%s", commandId);
  speakerTestStopRequested_ = false;
  speakerTestRequested_ = true;
  Serial.printf("[speaker-test] 已收到播放指令：%s\n", speakerTestId_);
  return true;
}

void VoiceAudioCapture::stopSpeakerTest() {
  if (!speakerTestPlaying_ && !speakerTestRequested_) {
    Serial.println("[speaker-test] 当前没有正在播放的测试音");
    return;
  }
  speakerTestRequested_ = false;
  speakerTestStopRequested_ = true;
  Serial.println("[speaker-test] 已请求停止播放");
}

bool VoiceAudioCapture::takeSpeakerTestFinished(bool &stopped) {
  if (!speakerTestFinished_) return false;
  stopped = speakerTestStopped_;
  speakerTestFinished_ = false;
  speakerTestStopped_ = false;
  return true;
}

bool VoiceAudioCapture::requestTts(const char *text) {
  if (!text || !text[0]) {
    Serial.println("[tts] 播报文本为空，拒绝");
    return false;
  }
  if (strlen(text) >= sizeof(ttsText_)) {
    Serial.println("[tts] 播报文本过长，拒绝");
    return false;
  }
  if (ttsPlaying_) {
    // 正在播旧回答：先停旧的，播完再播新的
    ttsStopRequested_ = true;
  }
  snprintf(ttsText_, sizeof(ttsText_), "%s", text);
  ttsRequested_ = true;
  Serial.printf("[tts] 已投递播报文本（%u 字节）\n",
                static_cast<unsigned>(strlen(text)));
  return true;
}

void VoiceAudioCapture::stopTts() {
  if (!ttsPlaying_ && !ttsRequested_) {
    Serial.println("[tts] 当前没有正在播放或排队的合成语音");
    return;
  }
  ttsRequested_ = false;
  ttsStopRequested_ = true;
  Serial.println("[tts] 已请求停止合成播报");
}

bool VoiceAudioCapture::takeTtsFinished(bool &stopped) {
  if (!ttsFinished_) return false;
  stopped = ttsStopped_;
  ttsFinished_ = false;
  ttsStopped_ = false;
  return true;
}

void VoiceAudioCapture::playTts(const char *text) {
  if (!speakerInstalled_) {
    Serial.println("[tts] 功放未初始化，跳过合成播报");
    ttsStopped_ = true;
    ttsFinished_ = true;
    return;
  }
  ttsPlaying_ = true;
  ttsStopRequested_ = false;
  bool stopped = false;
  const esp_err_t error = tts_playback_run_fixed_text(
      kSpeakerPort, &ttsStopRequested_, text, &stopped);
  ttsPlaying_ = false;
  ttsStopRequested_ = false;
  ttsStopped_ = stopped;
  ttsFinished_ = true;
  if (error != ESP_OK && !stopped) {
    Serial.printf("[tts] 合成播放出错：%s\n", esp_err_to_name(error));
  }
}

void VoiceAudioCapture::listenForWake() {
  int32_t raw[kReadFrames];
  size_t bytesRead = 0;
  const esp_err_t error = i2s_read(kMicPort, raw, sizeof(raw), &bytesRead,
                                   portMAX_DELAY);
  if (error != ESP_OK) {
    Serial.printf("[voice] 监听读取失败: %s\n", esp_err_to_name(error));
    return;
  }
  int16_t pcm[kReadFrames];
  const size_t frames = bytesRead / sizeof(int32_t);
  int64_t sumSquares = 0;
  int16_t peak = 0;
  for (size_t i = 0; i < frames; ++i) {
    pcm[i] = convertSample(raw[i]);
    sumSquares += static_cast<int32_t>(pcm[i]) * pcm[i];
    const int16_t magnitude = pcm[i] == INT16_MIN ? INT16_MAX : abs(pcm[i]);
    if (magnitude > peak) peak = magnitude;
  }
  const uint32_t nowMs = millis();
  const bool detected = wakeModel_.feed(pcm, frames, nowMs);
  if (static_cast<uint32_t>(nowMs - lastWakeDebugMs_) >= 1000) {
    const uint32_t rms = frames == 0
        ? 0
        : static_cast<uint32_t>(sqrt(static_cast<double>(sumSquares) / frames));
    Serial.printf("[wake-debug] frames=%u rms=%u peak=%d probability=%u threshold=%u feat=%u reset=%u since=%us\n", static_cast<unsigned>(frames), static_cast<unsigned>(rms), peak, static_cast<unsigned>(wakeModel_.lastProbability()), static_cast<unsigned>(wakeModel_.probabilityCutoff()), static_cast<unsigned>(wakeModel_.lastFeatureEnergy()), static_cast<unsigned>(wakeModel_.resetCount()), static_cast<unsigned>(wakeModel_.msSinceReset() / 1000));
    lastWakeDebugMs_ = nowMs;
  }
  if (detected) {
    handleWake(false);
  }
}

void VoiceAudioCapture::handleWake(bool forced) {
  Serial.println(forced ? "[wake] 测试强制唤醒，开始录音" :
                           "[wake] 检测到唤醒词，开始录音");
  wakeEvent_ = true;
  playWakePrompt();
  captureAndUpload();
  wakeModel_.reset();
}

void VoiceAudioCapture::playWakePrompt() {
  if (!speakerInstalled_) return;

  constexpr size_t kStereoSamples = kReadFrames * 2;
  int16_t stereo[kStereoSamples];
  const size_t totalSamples = yoy_wake_prompt_pcm_len / sizeof(int16_t);
  size_t offset = 0;
  while (offset < totalSamples) {
    const size_t count = min(kReadFrames, totalSamples - offset);
    int16_t mono[kReadFrames];
    memcpy(mono, yoy_wake_prompt_pcm + offset * sizeof(int16_t),
           count * sizeof(int16_t));
    for (size_t i = 0; i < count; ++i) {
      stereo[i * 2] = mono[i];
      stereo[i * 2 + 1] = mono[i];
    }
    size_t written = 0;
    const esp_err_t error = i2s_write(kSpeakerPort, stereo,
                                      count * sizeof(int16_t) * 2, &written,
                                      portMAX_DELAY);
    if (error != ESP_OK) {
      Serial.printf("[voice] 唤醒提示音播放失败: %s\n", esp_err_to_name(error));
      break;
    }
    offset += count;
  }
  i2s_zero_dma_buffer(kSpeakerPort);
  Serial.printf("[voice] 已播放提示：你好，有什么可以帮你；PCM=%u bytes，单声道帧=%u\n",
                static_cast<unsigned>(yoy_wake_prompt_pcm_len),
                static_cast<unsigned>(totalSamples));
}

void VoiceAudioCapture::playSpeakerTest() {
  if (!speakerInstalled_) {
    Serial.println("[speaker-test] 功放未初始化，跳过播放");
    speakerTestStopped_ = true;
    speakerTestFinished_ = true;
    return;
  }

  constexpr size_t kStereoSamples = kReadFrames * 2;
  int16_t stereo[kStereoSamples];
  const size_t totalSamples = yoy_speaker_test_pcm_len / sizeof(int16_t);
  size_t offset = 0;
  speakerTestPlaying_ = true;
  speakerTestStopRequested_ = false;
  bool playbackFailed = false;
  Serial.printf("[speaker-test] 开始播放：%s，PCM=%u bytes，约 %.1f 秒\n", speakerTestId_, static_cast<unsigned>(yoy_speaker_test_pcm_len), static_cast<double>(totalSamples) / kSampleRate);
  while (offset < totalSamples && !speakerTestStopRequested_) {
    const size_t count = min(kReadFrames, totalSamples - offset);
    for (size_t i = 0; i < count; ++i) {
      const int16_t sample = yoy_speaker_test_pcm[offset + i];
      stereo[i * 2] = sample;
      stereo[i * 2 + 1] = sample;
    }
    size_t written = 0;
    const esp_err_t error = i2s_write(kSpeakerPort, stereo, count * sizeof(int16_t) * 2, &written, portMAX_DELAY);
    if (error != ESP_OK) {
      Serial.printf("[speaker-test] 播放失败：%s\n", esp_err_to_name(error));
      playbackFailed = true;
      break;
    }
    offset += count;
  }
  i2s_zero_dma_buffer(kSpeakerPort);
  speakerTestPlaying_ = false;
  const bool stopped = speakerTestStopRequested_ || playbackFailed;
  speakerTestStopRequested_ = false;
  speakerTestStopped_ = stopped;
  speakerTestFinished_ = true;
  Serial.printf("[speaker-test] %s：%u/%u 帧\n", playbackFailed ? "播放失败" : stopped ? "已停止" : "播放完成", static_cast<unsigned>(offset), static_cast<unsigned>(totalSamples));
}

void VoiceAudioCapture::captureAndUpload() {
  int16_t *pcm = static_cast<int16_t *>(ps_malloc(kMaxRecordSamples * sizeof(int16_t)));
  if (!pcm) {
    Serial.println("[voice] PSRAM 分配录音缓冲失败");
    return;
  }

  Serial.printf("[voice] 开始录音（最长 %lu 秒，静音 %lu ms 自动停止），请对着麦克风说话\n",
                static_cast<unsigned long>(kMaxRecordSeconds),
                static_cast<unsigned long>(kSilenceCutoffMs));
  const size_t frames = capture(pcm, kMaxRecordSamples);
  if (frames > 0) {
    Serial.printf("[voice] 录音完成（%u 帧），开始上传 PCM\n",
                  static_cast<unsigned>(frames));
    upload(pcm, frames);
  }
  free(pcm);
}

size_t VoiceAudioCapture::capture(int16_t *pcm, size_t maxSamples) {
  if (!micInstalled_) return 0;
  const size_t silenceCutoffSamples = kSampleRate * kSilenceCutoffMs / 1000;
  int32_t raw[kReadFrames];
  size_t written = 0;
  size_t silenceSamples = 0;
  while (written < maxSamples) {
    size_t bytesRead = 0;
    const esp_err_t error = i2s_read(kMicPort, raw, sizeof(raw), &bytesRead,
                                     portMAX_DELAY);
    if (error != ESP_OK) {
      Serial.printf("[voice] I2S0 读取失败: %s\n", esp_err_to_name(error));
      return 0;
    }
    const size_t frames = bytesRead / sizeof(int32_t);
    const size_t taken = min(frames, maxSamples - written);
    int64_t sumSquares = 0;
    for (size_t i = 0; i < taken; ++i) {
      const int16_t sample = convertSample(raw[i]);
      pcm[written + i] = sample;
      sumSquares += static_cast<int32_t>(sample) * sample;
    }
    written += taken;
    const uint32_t rms = taken == 0
        ? 0
        : static_cast<uint32_t>(sqrt(static_cast<double>(sumSquares) / taken));
    if (rms < kSilenceRmsThreshold) {
      silenceSamples += taken;
      if (silenceSamples >= silenceCutoffSamples) break;
    } else {
      silenceSamples = 0;
    }
  }
  return written;
}

bool VoiceAudioCapture::upload(const int16_t *pcm, size_t sampleCount) {
  const IPAddress daemon = connectionDaemonIp();
  if (daemon == IPAddress(0, 0, 0, 0)) {
    Serial.println("[voice] 尚未发现 daemon，放弃本次上传");
    return false;
  }

  WiFiClient client;
  if (!client.connect(daemon, kDaemonAudioPort, 3000)) {
    Serial.printf("[voice] 连接 daemon %s:%u 失败\n", daemon.toString().c_str(),
                  kDaemonAudioPort);
    return false;
  }

  const size_t totalBytes = sampleCount * sizeof(int16_t);
  client.printf("POST /audio HTTP/1.1\r\nHost: %s\r\n"
                "Transfer-Encoding: chunked\r\n"
                "Content-Type: audio/pcm\r\n"
                "X-Audio-Sample-Rate: %d\r\n"
                "X-Audio-Channels: 1\r\n"
                "X-Audio-Sample-Width: 2\r\n\r\n",
                daemon.toString().c_str(), kSampleRate);

  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(pcm);
  size_t offset = 0;
  while (offset < totalBytes) {
    const size_t count = min(kUploadChunkBytes, totalBytes - offset);
    client.printf("%x\r\n", static_cast<unsigned>(count));
    if (client.write(bytes + offset, count) != count) {
      client.stop();
      Serial.println("[voice] PCM 上传中断");
      return false;
    }
    client.print("\r\n");
    offset += count;
  }
  client.print("0\r\n\r\n");

  const uint32_t deadline = millis() + 5000;
  while (!client.available() && client.connected() && millis() < deadline) {
    delay(10);
  }
  String status = client.readStringUntil('\n');
  client.stop();
  const bool accepted = status.indexOf(" 201 ") >= 0;
  Serial.printf("[voice] 上传%s：%u bytes，响应=%s",
                accepted ? "成功" : "失败", static_cast<unsigned>(totalBytes),
                status.c_str());
  return accepted;
}
