// 硬件通路测试：I2S1 → MAX98357A → 喇叭（8Ω 2W 腔体式）
//
// 目的只有一个：验证「功放→喇叭」这条线接对了、能出声。
// 不属于产品固件，主固件（src/）一行音频代码都没有，两者互不影响。
//
// 刷入：~/.venvs/platformio/bin/pio run -e tonetest -t upload
// 看日志：~/.venvs/platformio/bin/pio device monitor -e tonetest
//
// 接线（与 docs/硬件/硬件方案.md 的接线表一致）：
//   功放 Vin  → 开发板 3V3        功放 GND → GND
//     ⚠️ 实测：接 5V/IN 完全没声音，改接 3V3 才出声（2026-07-30）
//   功放 BCLK → GPIO 15
//   功放 LRC  → GPIO 16
//   功放 DIN  → GPIO 17
//   功放 GAIN / SD → 悬空（板载电阻给默认值）
//   喇叭两根线 → 功放 PH2.0 座，**两根都不许接 GND**（BTL 差分输出，接地烧板）

#include <Arduino.h>
#include <driver/i2s.h>
#include <math.h>

namespace {

constexpr i2s_port_t kI2sPort = I2S_NUM_1;  // 麦克风将来占 I2S0，这里用 I2S1
constexpr int kPinBclk = 15;
constexpr int kPinLrc = 16;
constexpr int kPinDin = 17;

constexpr int kSampleRate = 44100;
constexpr size_t kChunkFrames = 256;  // 每次喂给 I2S 的帧数

// 音量 30%。MAX98357A 在 8Ω 下满幅约 1.7W(5V) / 0.7W(3V3)，拉满会过驱失真。
// 排查「到底响不响」时可临时改成 0.90f + 方波，同音量下比正弦响得多。
constexpr float kAmplitude = 0.30f;
constexpr bool kUseSquare = false;

int16_t g_chunk[kChunkFrames * 2];  // 立体声交织，左右写同一份（功放是单声道）

void i2sSetup() {
  i2s_config_t cfg = {};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = kSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 8;
  cfg.dma_buf_len = kChunkFrames;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;  // DMA 跑空时自动填 0，避免尾音循环成噪声
  cfg.fixed_mclk = 0;

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kPinBclk;
  pins.ws_io_num = kPinLrc;
  pins.data_out_num = kPinDin;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  esp_err_t err = i2s_driver_install(kI2sPort, &cfg, 0, nullptr);
  Serial.printf("[i2s] driver_install: %s\n", esp_err_to_name(err));
  err = i2s_set_pin(kI2sPort, &pins);
  Serial.printf("[i2s] set_pin(BCLK=%d LRC=%d DIN=%d): %s\n", kPinBclk, kPinLrc,
                kPinDin, esp_err_to_name(err));
  i2s_zero_dma_buffer(kI2sPort);
}

// 播一个正弦音。首尾各 5ms 淡入淡出，否则波形突变会「啪」一声爆音。
void playTone(float freqHz, uint32_t durationMs) {
  const uint32_t total =
      static_cast<uint32_t>(static_cast<uint64_t>(kSampleRate) * durationMs / 1000);
  const uint32_t fade = kSampleRate / 200;
  const float step = 2.0f * static_cast<float>(M_PI) * freqHz / kSampleRate;

  float phase = 0.0f;
  uint32_t done = 0;
  while (done < total) {
    const uint32_t n = min(static_cast<uint32_t>(kChunkFrames), total - done);
    for (uint32_t i = 0; i < n; i++) {
      const uint32_t idx = done + i;
      float env = 1.0f;
      if (idx < fade) {
        env = static_cast<float>(idx) / fade;
      } else if (total - idx < fade) {
        env = static_cast<float>(total - idx) / fade;
      }
      const float wave = kUseSquare ? (sinf(phase) >= 0.0f ? 1.0f : -1.0f) : sinf(phase);
      const int16_t s = static_cast<int16_t>(wave * kAmplitude * env * 32767.0f);
      phase += step;
      if (phase > 2.0f * static_cast<float>(M_PI)) {
        phase -= 2.0f * static_cast<float>(M_PI);
      }
      g_chunk[i * 2] = s;
      g_chunk[i * 2 + 1] = s;
    }
    size_t written = 0;
    i2s_write(kI2sPort, g_chunk, n * 2 * sizeof(int16_t), &written, portMAX_DELAY);
    done += n;
  }
}

void playSilence(uint32_t durationMs) {
  memset(g_chunk, 0, sizeof(g_chunk));
  const uint32_t total =
      static_cast<uint32_t>(static_cast<uint64_t>(kSampleRate) * durationMs / 1000);
  uint32_t done = 0;
  while (done < total) {
    const uint32_t n = min(static_cast<uint32_t>(kChunkFrames), total - done);
    size_t written = 0;
    i2s_write(kI2sPort, g_chunk, n * 2 * sizeof(int16_t), &written, portMAX_DELAY);
    done += n;
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== YOY 功放通路测试 (MAX98357A / I2S1) ===");
  Serial.printf("采样率 %d Hz，音量 %d%%\n", kSampleRate,
                static_cast<int>(kAmplitude * 100));

  i2sSetup();

  // 开机三连音（Do-Mi-Sol），听到就说明通路 OK
  Serial.println("[play] 开机提示音 523 / 659 / 784 Hz");
  playTone(523.25f, 150);
  playTone(659.25f, 150);
  playTone(783.99f, 250);
  playSilence(50);
  Serial.println("[play] 完成。之后每 3 秒响一声 1kHz 短音。");
}

void loop() {
  static uint32_t count = 0;
  delay(3000);
  count++;
  Serial.printf("[play] 第 %lu 声 1kHz\n", static_cast<unsigned long>(count));
  playTone(1000.0f, 200);
  playSilence(30);
}
