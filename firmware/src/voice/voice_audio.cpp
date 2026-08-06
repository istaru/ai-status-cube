#include "voice_audio.h"

#include <WiFi.h>
#include <driver/i2s.h>

#include "network/network.h"

namespace {
constexpr i2s_port_t kMicPort = I2S_NUM_0;
constexpr int kPinMicSck = 4;
constexpr int kPinMicWs = 5;
constexpr int kPinMicSd = 6;
constexpr int kSampleRate = 16000;
constexpr uint32_t kRecordSeconds = 3;
constexpr size_t kRecordSamples = kSampleRate * kRecordSeconds;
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
}  // namespace

void VoiceAudioCapture::begin() {
  micInstalled_ = installMic();
  if (!micInstalled_) {
    Serial.println("[voice] 麦克风初始化失败，语音功能不可用");
    return;
  }
  const bool wakeReady = wakeModel_.begin();
  xTaskCreatePinnedToCore(taskEntry, "voice-audio", 8192, this, 1, nullptr, 0);
  Serial.printf("[voice] 音频监听已就绪；microWakeWord=%s；串口输入 v 可强制录音\n",
                wakeReady ? "已启用" : "未启用");
}

void VoiceAudioCapture::requestCapture() {
  if (busy_) {
    Serial.println("[voice] 正在录音或上传，请稍候");
    return;
  }
  requested_ = true;
}

void VoiceAudioCapture::taskEntry(void *context) {
  static_cast<VoiceAudioCapture *>(context)->taskLoop();
}

void VoiceAudioCapture::taskLoop() {
  while (true) {
    if (requested_ && !busy_) {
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
  for (size_t i = 0; i < frames; ++i) pcm[i] = convertSample(raw[i]);
  if (wakeModel_.feed(pcm, frames, millis())) {
    Serial.println("[wake] 检测到唤醒词，开始录音");
    busy_ = true;
    captureAndUpload();
    wakeModel_.reset();
    busy_ = false;
  }
}

void VoiceAudioCapture::captureAndUpload() {
  int16_t *pcm = static_cast<int16_t *>(ps_malloc(kRecordSamples * sizeof(int16_t)));
  if (!pcm) {
    Serial.println("[voice] PSRAM 分配录音缓冲失败");
    return;
  }

  Serial.printf("[voice] 开始录音 %lu 秒，请对着麦克风说话\n",
                static_cast<unsigned long>(kRecordSeconds));
  const bool recorded = capture(pcm, kRecordSamples);
  if (recorded) {
    Serial.println("[voice] 录音完成，开始上传 PCM");
    upload(pcm, kRecordSamples);
  }
  free(pcm);
}

bool VoiceAudioCapture::capture(int16_t *pcm, size_t sampleCount) {
  if (!micInstalled_) return false;
  int32_t raw[kReadFrames];
  size_t written = 0;
  while (written < sampleCount) {
    size_t bytesRead = 0;
    const esp_err_t error = i2s_read(kMicPort, raw, sizeof(raw), &bytesRead,
                                     portMAX_DELAY);
    if (error != ESP_OK) {
      Serial.printf("[voice] I2S0 读取失败: %s\n", esp_err_to_name(error));
      return false;
    }
    const size_t frames = bytesRead / sizeof(int32_t);
    for (size_t i = 0; i < frames && written < sampleCount; ++i) {
      pcm[written++] = convertSample(raw[i]);
    }
  }
  return true;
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
