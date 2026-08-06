// 硬件通路测试：MS4030 麦克风（I2S0 录音）→ MAX98357A（I2S1 回放）
//
// 目的有两个：
//   1. 验证「麦克风→I2S0」接线正确、能采到有效音频（串口音量条）；
//   2. 验证「录→存→播」全链路：每 12 秒录 3 秒自己的声音，原样从喇叭放出来。
//      能听到自己的声音 = 麦克风、DMA 缓冲、PSRAM、功放四条全通。
// 不属于产品固件，主固件（src/）不受影响。
//
// 刷入（Mac）：~/.venvs/platformio/bin/pio run -e mictest -t upload
// 看日志：   ~/.venvs/platformio/bin/pio device monitor -e mictest
//
// 接线（与 docs/硬件/硬件方案.md 一致）：
//   麦克风 SCK → GPIO 4   WS → GPIO 5   SD → GPIO 6   L/R → GND（左声道）
//   功放  BCLK → GPIO 15  LRC → GPIO 16  DIN → GPIO 17  Vin → 3V3（接 5V 实测无声）

#include <Arduino.h>
#include <driver/i2s.h>
#include <esp_heap_caps.h>
#include <math.h>

namespace {

// ---- 麦克风（I2S0，MS4030 兼容 INMP441 协议：32bit 槽内 24bit 左对齐数据）----
constexpr i2s_port_t kMicPort = I2S_NUM_0;
constexpr int kPinMicSck = 4;
constexpr int kPinMicWs = 5;
constexpr int kPinMicSd = 6;

// ---- 功放（I2S1，引脚与 tonetest 一致，两路总线互不冲突）----
constexpr i2s_port_t kAmpPort = I2S_NUM_1;
constexpr int kPinAmpBclk = 15;
constexpr int kPinAmpLrc = 16;
constexpr int kPinAmpDin = 17;

constexpr int kSampleRate = 16000;  // 语音链路统一 16kHz（技术方案-语音链路.md）
constexpr size_t kReadFrames = 256;  // 每次 i2s_read 的帧数

// 32bit 原始样本 → 16bit 的右移位数。INMP441 系数据是 24bit 左对齐（占满高 3 字节），
// >>16 幅值最「标准」但日常说话偏小；>>11 音量大但近距大喊可能削顶（有钳位保护）。
// 拿不准就看串口打印的 raw peak：长期 <2^20 说明可以减位数，频繁顶满 ±2^23 说明要加。
constexpr int kShiftBits = 11;

// 录放测试：3 秒 16bit PCM = 96KB，放 PSRAM（N16R8 有 8MB，毫无压力）
constexpr uint32_t kRecordSeconds = 3;
constexpr size_t kRecordSamples = kSampleRate * kRecordSeconds;
int16_t* g_recordBuf = nullptr;

int32_t g_rawBuf[kReadFrames];   // I2S0 原始 32bit
int16_t g_pcmBuf[kReadFrames];   // 转换后的 16bit
int16_t g_playBuf[kReadFrames * 2];  // 回放时复制成立体声交织（功放单声道，左右同数据）

int16_t convertSample(int32_t raw) {
  int32_t v = raw >> kShiftBits;
  if (v > 32767) v = 32767;
  if (v < -32768) v = -32768;
  return static_cast<int16_t>(v);
}

void micSetup() {
  i2s_config_t cfg = {};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
  cfg.sample_rate = kSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;  // INMP441 协议固定 32bit 槽
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;   // L/R 接地 = 左声道
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 8;
  cfg.dma_buf_len = kReadFrames;
  cfg.use_apll = false;

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kPinMicSck;
  pins.ws_io_num = kPinMicWs;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = kPinMicSd;

  esp_err_t err = i2s_driver_install(kMicPort, &cfg, 0, nullptr);
  Serial.printf("[mic] driver_install: %s\n", esp_err_to_name(err));
  err = i2s_set_pin(kMicPort, &pins);
  Serial.printf("[mic] set_pin(SCK=%d WS=%d SD=%d): %s\n", kPinMicSck, kPinMicWs,
                kPinMicSd, esp_err_to_name(err));
}

void ampSetup() {
  i2s_config_t cfg = {};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = kSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 8;
  cfg.dma_buf_len = kReadFrames;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kPinAmpBclk;
  pins.ws_io_num = kPinAmpLrc;
  pins.data_out_num = kPinAmpDin;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  esp_err_t err = i2s_driver_install(kAmpPort, &cfg, 0, nullptr);
  Serial.printf("[amp] driver_install: %s\n", esp_err_to_name(err));
  err = i2s_set_pin(kAmpPort, &pins);
  Serial.printf("[amp] set_pin(BCLK=%d LRC=%d DIN=%d): %s\n", kPinAmpBclk,
                kPinAmpLrc, kPinAmpDin, esp_err_to_name(err));
  i2s_zero_dma_buffer(kAmpPort);
}

// 读一批麦克风数据并转成 16bit PCM，返回帧数；同时累计 RMS / 峰值统计。
size_t micReadChunk(float* sumSq, int32_t* rawPeak, int16_t* pcmPeak) {
  size_t bytesRead = 0;
  i2s_read(kMicPort, g_rawBuf, sizeof(g_rawBuf), &bytesRead, portMAX_DELAY);
  const size_t frames = bytesRead / sizeof(int32_t);
  for (size_t i = 0; i < frames; i++) {
    const int32_t raw = g_rawBuf[i];
    const int16_t pcm = convertSample(raw);
    g_pcmBuf[i] = pcm;
    *sumSq += static_cast<float>(pcm) * pcm;
    const int32_t absRaw = raw == INT32_MIN ? INT32_MAX : abs(raw);
    if (absRaw > *rawPeak) *rawPeak = absRaw;
    const int16_t absPcm = pcm == INT16_MIN ? INT16_MAX : abs(pcm);
    if (absPcm > *pcmPeak) *pcmPeak = absPcm;
  }
  return frames;
}

// 串口音量条：安静环境应只有 0~3 格，正常说话 5~15 格。
// 若 raw peak 恒为 0 或恒为同一个死值（如 1073741824），说明接线/声道不对。
void volumeMeterTick() {
  float sumSq = 0.0f;
  int32_t rawPeak = 0;
  int16_t pcmPeak = 0;
  size_t total = 0;
  // 采 200ms 做统计（16kHz × 0.2s = 3200 帧）
  while (total < kSampleRate / 5) {
    total += micReadChunk(&sumSq, &rawPeak, &pcmPeak);
  }
  const float rms = sqrtf(sumSq / total);
  const int bars = static_cast<int>(rms / 32768.0f * 40.0f);
  Serial.printf("[meter] rms=%6.0f pcmPeak=%6d rawPeak=%10ld |",
                static_cast<double>(rms), pcmPeak, static_cast<long>(rawPeak));
  for (int i = 0; i < min(bars, 40); i++) Serial.print('#');
  Serial.println();
}

void record3Seconds() {
  Serial.printf("[rec] 开始录 %lu 秒，请对着麦克风说话...\n",
                static_cast<unsigned long>(kRecordSeconds));
  size_t done = 0;
  while (done < kRecordSamples) {
    size_t bytesRead = 0;
    i2s_read(kMicPort, g_rawBuf, sizeof(g_rawBuf), &bytesRead, portMAX_DELAY);
    const size_t frames = bytesRead / sizeof(int32_t);
    for (size_t i = 0; i < frames && done < kRecordSamples; i++) {
      g_recordBuf[done++] = convertSample(g_rawBuf[i]);
    }
  }
  Serial.println("[rec] 完成，马上回放。");
}

void playbackRecord() {
  size_t done = 0;
  while (done < kRecordSamples) {
    const size_t n = min(kReadFrames, kRecordSamples - done);
    for (size_t i = 0; i < n; i++) {
      g_playBuf[i * 2] = g_recordBuf[done + i];
      g_playBuf[i * 2 + 1] = g_recordBuf[done + i];
    }
    size_t written = 0;
    i2s_write(kAmpPort, g_playBuf, n * 2 * sizeof(int16_t), &written,
              portMAX_DELAY);
    done += n;
  }
  i2s_zero_dma_buffer(kAmpPort);  // 清尾部残音
  Serial.println("[play] 回放完成。");
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== YOY 麦克风通路测试 (MS4030 / I2S0 + MAX98357A / I2S1) ===");
  Serial.printf("采样率 %d Hz，右移 %d 位\n", kSampleRate, kShiftBits);

  g_recordBuf = static_cast<int16_t*>(heap_caps_malloc(
      kRecordSamples * sizeof(int16_t), MALLOC_CAP_SPIRAM));
  if (g_recordBuf == nullptr) {
    g_recordBuf = static_cast<int16_t*>(malloc(kRecordSamples * sizeof(int16_t)));
    Serial.println("[mem] PSRAM 分配失败，退回内部 RAM");
  } else {
    Serial.printf("[mem] 录音缓冲 %u KB @ PSRAM\n",
                  static_cast<unsigned>(kRecordSamples * sizeof(int16_t) / 1024));
  }

  micSetup();
  ampSetup();

  Serial.println("[run] 音量条持续输出；每 12 秒自动录 3 秒并回放。");
}

void loop() {
  // 12 秒周期：前 9 秒跑音量条，后 3 秒录音并回放
  const uint32_t cycleStart = millis();
  while (millis() - cycleStart < 9000) {
    volumeMeterTick();
  }
  record3Seconds();
  playbackRecord();
}
