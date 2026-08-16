#include <inttypes.h>
#include <stdbool.h>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "tts_playback_idf.h"

static const char *TAG = "esp_tts_poc";

static const i2s_port_t kSpeakerPort = I2S_NUM_1;
static const gpio_num_t kPinSpeakerBclk = GPIO_NUM_15;
static const gpio_num_t kPinSpeakerLrc = GPIO_NUM_16;
static const gpio_num_t kPinSpeakerDin = GPIO_NUM_17;
static const gpio_num_t kStopButtonPin = GPIO_NUM_18;
static const uint32_t kSampleRateHz = 16000;
static const size_t kDmaDescriptorCount = 8;
static const size_t kDmaFramesPerDescriptor = 256;
static const char *kFixedText = "你好，我是佑伊。端侧语音合成播放验证开始。";

static i2s_chan_handle_t speaker_channel;

static void log_flash_and_heap_summary(void) {
  ESP_LOGI(TAG, "Flash 与资源检查开始");
  uint32_t flash_size_bytes = 0;
  const esp_err_t flash_err = esp_flash_get_size(NULL, &flash_size_bytes);
  if (flash_err != ESP_OK) {
    ESP_LOGE(TAG, "Flash 容量读取失败: %s", esp_err_to_name(flash_err));
  } else {
    ESP_LOGI(TAG, "Flash 容量: bytes=%" PRIu32 " MiB=%" PRIu32,
             flash_size_bytes, flash_size_bytes / (1024 * 1024));
  }
  ESP_LOGI(TAG,
           "heap internal_free=%" PRIu32 " internal_largest=%" PRIu32
           " psram_free=%" PRIu32 " psram_largest=%" PRIu32,
           heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
           heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
           heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
  ESP_LOGI(TAG, "Flash 与资源检查完成");
}

static esp_err_t initialize_stop_button(void) {
  ESP_LOGI(TAG, "GPIO18 停止按钮初始化开始");
  const gpio_config_t config = {
      .pin_bit_mask = 1ULL << kStopButtonPin,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  const esp_err_t err = gpio_config(&config);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "GPIO18 停止按钮初始化失败: %s", esp_err_to_name(err));
    return err;
  }
  ESP_LOGI(TAG, "GPIO18 停止按钮初始化完成，采用轮询语义");
  return ESP_OK;
}

static esp_err_t initialize_speaker(void) {
  ESP_LOGI(TAG,
           "I2S1/MAX98357A 初始化开始: rate=%" PRIu32
           " bits=16 slots=stereo bclk=%d lrc=%d din=%d dma=%u*%u",
           kSampleRateHz, kPinSpeakerBclk, kPinSpeakerLrc, kPinSpeakerDin,
           (unsigned)kDmaDescriptorCount, (unsigned)kDmaFramesPerDescriptor);

  const i2s_chan_config_t channel_config = {
      .id = kSpeakerPort,
      .role = I2S_ROLE_MASTER,
      .dma_desc_num = kDmaDescriptorCount,
      .dma_frame_num = kDmaFramesPerDescriptor,
      .auto_clear = true,
      .intr_priority = 0,
  };
  esp_err_t err = i2s_new_channel(&channel_config, &speaker_channel, NULL);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "I2S1 通道创建失败: %s", esp_err_to_name(err));
    return err;
  }

  const i2s_std_config_t standard_config = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRateHz),
      .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                   I2S_SLOT_MODE_STEREO),
      .gpio_cfg = {
          .mclk = I2S_GPIO_UNUSED,
          .bclk = kPinSpeakerBclk,
          .ws = kPinSpeakerLrc,
          .dout = kPinSpeakerDin,
          .din = I2S_GPIO_UNUSED,
          .invert_flags = {
              .mclk_inv = false,
              .bclk_inv = false,
              .ws_inv = false,
          },
      },
  };
  err = i2s_channel_init_std_mode(speaker_channel, &standard_config);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "I2S1 标准模式配置失败: %s", esp_err_to_name(err));
    i2s_del_channel(speaker_channel);
    speaker_channel = NULL;
    return err;
  }

  ESP_LOGI(TAG, "I2S1/MAX98357A 初始化完成，PCM 单声道将由播放模块复制为左右声道");
  return ESP_OK;
}

static const char *level_label(int level) {
  return level ? "高(断开)" : "低(接地)";
}

static void wait_for_stop_button_press_and_release(void) {
  ESP_LOGI(TAG, "请按一次 GPIO18 按钮以开始播放（先按下再松开）");
  ESP_LOGI(TAG, "连通性诊断: GPIO18 电平变化与每 2 秒心跳会打印到日志");
  int last_level = gpio_get_level(kStopButtonPin);
  ESP_LOGI(TAG, "GPIO18 初始电平: %d (%s)", last_level,
           level_label(last_level));
  enum { WAIT_LOW, WAIT_HIGH } gate_state = WAIT_LOW;
  uint32_t heartbeat_ms = 0;
  uint32_t hold_ms = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(10));
    heartbeat_ms += 10;
    if (heartbeat_ms >= 2000) {
      heartbeat_ms = 0;
      ESP_LOGI(TAG, "GPIO18 当前电平: %d (%s)", last_level,
               level_label(last_level));
    }
    const int level = gpio_get_level(kStopButtonPin);
    if (level != last_level) {
      ESP_LOGI(TAG, "GPIO18 电平变化: %d → %d (%s)", last_level, level,
               level_label(level));
      last_level = level;
      hold_ms = 0;
    } else {
      hold_ms += 10;
    }
    if (gate_state == WAIT_LOW) {
      if (last_level == 0 && hold_ms >= 50) {
        ESP_LOGI(TAG, "GPIO18 已稳定按下，等待松开");
        gate_state = WAIT_HIGH;
        hold_ms = 0;
      }
    } else if (last_level == 1 && hold_ms >= 50) {
      ESP_LOGI(TAG, "GPIO18 已松开，开始播放");
      return;
    }
  }
}

static void delete_speaker(void) {
  ESP_LOGI(TAG, "I2S1 通道释放开始");
  if (speaker_channel == NULL) {
    ESP_LOGI(TAG, "I2S1 通道释放完成: 无需释放");
    return;
  }
  const esp_err_t err = i2s_del_channel(speaker_channel);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "I2S1 通道释放失败: %s", esp_err_to_name(err));
    return;
  }
  speaker_channel = NULL;
  ESP_LOGI(TAG, "I2S1 通道释放完成");
}

void app_main(void) {
  ESP_LOGI(TAG, "ESP-TTS 隔离 IDF POC 启动: target=ESP32-S3-N16R8");
  ESP_LOGI(TAG, "范围: ESP-IDF 5.5.4 + ESP-SR 2.5.0；不含 OTA、文件系统、model、ADF");
  log_flash_and_heap_summary();

  esp_err_t err = initialize_stop_button();
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "POC 提前结束: GPIO18 不可用");
    return;
  }
  err = initialize_speaker();
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "POC 提前结束: I2S1 不可用");
    return;
  }
  wait_for_stop_button_press_and_release();

  err = tts_playback_run_fixed_text(speaker_channel, kStopButtonPin, kFixedText);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "固定文本播放失败: %s", esp_err_to_name(err));
  } else {
    ESP_LOGI(TAG, "固定文本播放完成或已停止");
  }
  delete_speaker();
}
