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
#include <mp3dec.h>
#include <math.h>

#include "song_data.h"

namespace {

constexpr i2s_port_t kI2sPort = I2S_NUM_1;  // 麦克风将来占 I2S0，这里用 I2S1
constexpr int kPinBclk = 15;
constexpr int kPinLrc = 16;
constexpr int kPinDin = 17;

constexpr int kSampleRate = 44100;
constexpr size_t kChunkFrames = 256;  // 每次喂给 I2S 的帧数

// 音量 60%。MAX98357A 在 8Ω 下满幅约 1.7W(5V) / 0.7W(3V3)，仍可能过驱失真。
// 排查「到底响不响」时可临时改成 0.90f + 方波，同音量下比正弦响得多。
constexpr float kAmplitude = 0.60f;
constexpr bool kUseSquare = false;

int16_t g_chunk[kChunkFrames * 2];  // 立体声交织，左右写同一份（功放是单声道）
int16_t g_mp3Pcm[MAX_NCHAN * MAX_NSAMP * MAX_NGRAN];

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

void playSongForever() {
  Serial.printf("[song] 开始循环播放 MP3，文件=%u bytes\n",
                static_cast<unsigned>(yoy_song_mp3_len));
  while (true) {
    HMP3Decoder decoder = MP3InitDecoder();
    if (!decoder) {
      Serial.println("[song] MP3 解码器初始化失败");
      delay(1000);
      continue;
    }

    size_t offset = 0;
    uint32_t decodedFrames = 0;
    while (offset < yoy_song_mp3_len) {
      int remaining = static_cast<int>(yoy_song_mp3_len - offset);
      unsigned char *input = const_cast<unsigned char *>(yoy_song_mp3 + offset);
      const int syncOffset = MP3FindSyncWord(input, remaining);
      if (syncOffset < 0) break;
      input += syncOffset;
      remaining -= syncOffset;

      const int error = MP3Decode(decoder, &input, &remaining, g_mp3Pcm, 0);
      if (error != ERR_MP3_NONE) {
        offset += static_cast<size_t>(syncOffset + 1);
        continue;
      }

      MP3FrameInfo info = {};
      MP3GetLastFrameInfo(decoder, &info);
      if (info.samprate != kSampleRate || info.bitsPerSample != 16 ||
          (info.nChans != 1 && info.nChans != 2)) {
        Serial.printf("[song] 不支持的 MP3 帧：rate=%d bits=%d chans=%d\n",
                      info.samprate, info.bitsPerSample, info.nChans);
        offset = yoy_song_mp3_len;
        break;
      }

      const size_t samples = static_cast<size_t>(info.outputSamps);
      if (info.nChans == 2) {
        size_t written = 0;
        i2s_write(kI2sPort, g_mp3Pcm, samples * sizeof(int16_t), &written,
                  portMAX_DELAY);
        decodedFrames += static_cast<uint32_t>(samples / 2);
      } else {
        for (size_t i = 0; i < samples; ++i) {
          g_chunk[(i % kChunkFrames) * 2] = g_mp3Pcm[i];
          g_chunk[(i % kChunkFrames) * 2 + 1] = g_mp3Pcm[i];
          if (i % kChunkFrames == kChunkFrames - 1 || i + 1 == samples) {
            const size_t frames = i % kChunkFrames == kChunkFrames - 1
                ? kChunkFrames
                : (i % kChunkFrames) + 1;
            size_t written = 0;
            i2s_write(kI2sPort, g_chunk, frames * 2 * sizeof(int16_t),
                      &written, portMAX_DELAY);
          }
        }
        decodedFrames += static_cast<uint32_t>(samples);
      }
      offset = static_cast<size_t>(input - yoy_song_mp3);
    }

    i2s_zero_dma_buffer(kI2sPort);
    MP3FreeDecoder(decoder);
    Serial.printf("[song] 播放结束，已解码=%lu 帧，立即从头循环\n",
                  static_cast<unsigned long>(decodedFrames));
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

  delay(300);
  playSongForever();
}

void loop() {
}
