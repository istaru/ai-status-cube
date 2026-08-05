// 麦克风硬件通路测试：MS4030 → I2S0 → 串口 RMS/峰值
//
// 目的只有一个：验证麦克风供电、I2S 接线和采样数据是否正常。
// 不属于产品固件，也不驱动屏幕、功放或网络。
//
// 接线：
//   VDD → 3V3       GND → GND       L/R → GND（左声道）
//   SCK → GPIO 4    WS → GPIO 5     SD → GPIO 6
//
// 运行：~/.venvs/platformio/bin/pio run -e mictest -t upload
// 监视：~/.venvs/platformio/bin/pio device monitor -e mictest

#include <Arduino.h>
#include <driver/i2s.h>
#include <math.h>

namespace {

constexpr i2s_port_t kI2sPort = I2S_NUM_0;
constexpr int kPinSck = 4;
constexpr int kPinWs = 5;
constexpr int kPinSd = 6;
constexpr int kSampleRate = 16000;
constexpr size_t kChunkSamples = 256;
constexpr size_t kWindowSamples = kSampleRate;

int32_t g_samples[kChunkSamples];

bool i2sSetup() {
  i2s_config_t cfg = {};
  cfg.mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_RX);
  cfg.sample_rate = kSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 8;
  cfg.dma_buf_len = kChunkSamples;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = false;
  cfg.fixed_mclk = 0;

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kPinSck;
  pins.ws_io_num = kPinWs;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = kPinSd;

  esp_err_t err = i2s_driver_install(kI2sPort, &cfg, 0, nullptr);
  Serial.printf("[i2s] driver_install: %s\n", esp_err_to_name(err));
  if (err != ESP_OK) return false;

  err = i2s_set_pin(kI2sPort, &pins);
  Serial.printf("[i2s] set_pin(SCK=%d WS=%d SD=%d): %s\n", kPinSck, kPinWs,
                kPinSd, esp_err_to_name(err));
  if (err != ESP_OK) return false;

  i2s_zero_dma_buffer(kI2sPort);
  return true;
}

void printWindowStats(size_t samples, double sum, double sumSquares,
                      int64_t peak) {
  const double rms = sqrt(sumSquares / static_cast<double>(samples));
  const double fullScale = 131071.0;
  const double rmsPercent = rms / fullScale * 100.0;
  const double peakPercent = static_cast<double>(peak) / fullScale * 100.0;
  Serial.printf("[mic] samples=%u mean=%.1f rms=%.1f (%.2f%%) peak=%lld (%.2f%%)\n",
                static_cast<unsigned>(samples), sum / samples, rms, rmsPercent,
                static_cast<long long>(peak), peakPercent);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== YOY 麦克风通路测试 (MS4030 / I2S0) ===");
  Serial.println("安静时数值较低；说话、拍手或轻触麦克风时 RMS/peak 应明显升高。");

  if (!i2sSetup()) {
    Serial.println("[mic] I2S 初始化失败，停止采样。");
    while (true) delay(1000);
  }
}

void loop() {
  size_t samples = 0;
  double sum = 0.0;
  double sumSquares = 0.0;
  int64_t peak = 0;

  while (samples < kWindowSamples) {
    size_t bytesRead = 0;
    const esp_err_t err = i2s_read(kI2sPort, g_samples, sizeof(g_samples),
                                   &bytesRead, portMAX_DELAY);
    if (err != ESP_OK) {
      Serial.printf("[mic] i2s_read failed: %s bytes=%u\n",
                    esp_err_to_name(err), static_cast<unsigned>(bytesRead));
      delay(200);
      continue;
    }
    if (bytesRead == 0 || bytesRead % sizeof(g_samples[0]) != 0) {
      Serial.printf("[mic] invalid read bytes=%u\n",
                    static_cast<unsigned>(bytesRead));
      continue;
    }

    const size_t count = bytesRead / sizeof(g_samples[0]);
    for (size_t i = 0; i < count && samples < kWindowSamples; i++) {
      const int64_t sample = static_cast<int64_t>(g_samples[i]) >> 14;
      const int64_t absolute = sample < 0 ? -sample : sample;
      if (absolute > peak) peak = absolute;
      sum += static_cast<double>(sample);
      sumSquares += static_cast<double>(sample) * static_cast<double>(sample);
      samples++;
    }
  }

  printWindowStats(samples, sum, sumSquares, peak);
}
