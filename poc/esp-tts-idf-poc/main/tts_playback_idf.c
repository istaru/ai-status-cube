#include "tts_playback_idf.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "esp_tts.h"
#include "esp_tts_voice_xiaole.h"
#include "freertos/FreeRTOS.h"
#include "mbedtls/sha256.h"

#include "playback_session.h"
#include "voice_data_contract.h"

static const char *TAG = "tts_playback";

static const unsigned int kSpeechSpeed = 3;
static const TickType_t kI2sWriteTimeout = pdMS_TO_TICKS(100);
static const size_t kStereoFramesPerWrite = 256;

static uint32_t next_session_id = 1;

typedef struct {
  const esp_partition_t *voice_partition;
  const void *voice_data_mapping;
  esp_partition_mmap_handle_t voice_data_mapping_handle;
  esp_tts_voice_t *voice;
  esp_tts_handle_t tts;
  bool i2s_enabled;
} tts_playback_resources_t;

static void log_resource_snapshot(const char *stage, uint32_t session_id) {
  ESP_LOGI(TAG,
           "资源快照: session=%" PRIu32 " stage=%s internal_free=%" PRIu32
           " internal_largest=%" PRIu32 " psram_free=%" PRIu32
           " psram_largest=%" PRIu32,
           session_id, stage, heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
           heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
           heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

static int hex_nibble(char value) {
  if (value >= '0' && value <= '9') {
    return value - '0';
  }
  if (value >= 'a' && value <= 'f') {
    return value - 'a' + 10;
  }
  return -1;
}

static bool sha256_matches_contract(const uint8_t actual[32]) {
  const char *expected_hex = VOICE_DATA_LOCK_SHA256_HEX;
  for (size_t index = 0; index < 32; ++index) {
    const int high = hex_nibble(expected_hex[index * 2]);
    const int low = hex_nibble(expected_hex[index * 2 + 1]);
    if (high < 0 || low < 0 || actual[index] != (uint8_t)((high << 4) | low)) {
      return false;
    }
  }
  return expected_hex[64] == '\0';
}

static esp_err_t verify_voice_data_sha256(const void *data, uint32_t size_bytes,
                                          uint32_t session_id) {
  ESP_LOGI(TAG, "语音集 SHA-256 校验开始: session=%" PRIu32 " bytes=%" PRIu32,
           session_id, size_bytes);
  if (size_bytes != VOICE_DATA_LOCK_SIZE_BYTES) {
    ESP_LOGE(TAG,
             "语音集 SHA-256 校验失败: session=%" PRIu32
             " 原因=锁定大小不匹配 actual=%" PRIu32 " expected=%" PRIu32,
             session_id, size_bytes, (uint32_t)VOICE_DATA_LOCK_SIZE_BYTES);
    return ESP_ERR_INVALID_SIZE;
  }

  mbedtls_sha256_context sha256;
  uint8_t digest[32];
  mbedtls_sha256_init(&sha256);
  int mbedtls_err = mbedtls_sha256_starts(&sha256, 0);
  if (mbedtls_err == 0) {
    mbedtls_err = mbedtls_sha256_update(&sha256, data, size_bytes);
  }
  if (mbedtls_err == 0) {
    mbedtls_err = mbedtls_sha256_finish(&sha256, digest);
  }
  mbedtls_sha256_free(&sha256);
  if (mbedtls_err != 0) {
    ESP_LOGE(TAG,
             "语音集 SHA-256 校验失败: session=%" PRIu32 " 原因=mbedtls error=%d",
             session_id, mbedtls_err);
    return ESP_FAIL;
  }
  if (!sha256_matches_contract(digest)) {
    ESP_LOGE(TAG,
             "语音集 SHA-256 校验失败: session=%" PRIu32
             " 原因=分区内容与 voice_data.lock.json 不一致",
             session_id);
    return ESP_ERR_INVALID_CRC;
  }

  ESP_LOGI(TAG, "语音集 SHA-256 校验完成: session=%" PRIu32, session_id);
  return ESP_OK;
}

static esp_err_t map_and_verify_voice_data(tts_playback_resources_t *resources,
                                            uint32_t session_id) {
  ESP_LOGI(TAG, "voice_data 分区探测与校验开始: session=%" PRIu32, session_id);
  resources->voice_partition = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT,
      VOICE_DATA_LOCK_LABEL);
  if (resources->voice_partition == NULL) {
    ESP_LOGE(TAG,
             "voice_data 分区探测失败: session=%" PRIu32
             " 原因=类型、子类型或标签不匹配",
             session_id);
    return ESP_ERR_NOT_FOUND;
  }
  if (resources->voice_partition->size < VOICE_DATA_LOCK_SIZE_BYTES) {
    ESP_LOGE(TAG,
             "voice_data 分区探测失败: session=%" PRIu32
             " 原因=容量不足 size=%" PRIu32 " required=%" PRIu32,
             session_id, resources->voice_partition->size,
             (uint32_t)VOICE_DATA_LOCK_SIZE_BYTES);
    return ESP_ERR_INVALID_SIZE;
  }

  ESP_LOGI(TAG,
           "voice_data 分区: session=%" PRIu32 " address=0x%" PRIx32
           " size=%" PRIu32 " locked_bytes=%" PRIu32,
           session_id, resources->voice_partition->address,
           resources->voice_partition->size,
           (uint32_t)VOICE_DATA_LOCK_SIZE_BYTES);
  esp_err_t err = esp_partition_mmap(
      resources->voice_partition, 0, VOICE_DATA_LOCK_SIZE_BYTES,
      ESP_PARTITION_MMAP_DATA, &resources->voice_data_mapping,
      &resources->voice_data_mapping_handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "voice_data 映射失败: session=%" PRIu32 " error=%s",
             session_id, esp_err_to_name(err));
    return err;
  }

  err = verify_voice_data_sha256(resources->voice_data_mapping,
                                 VOICE_DATA_LOCK_SIZE_BYTES, session_id);
  if (err != ESP_OK) {
    return err;
  }
  log_resource_snapshot("voice_data_verified", session_id);
  ESP_LOGI(TAG, "voice_data 分区探测与校验完成: session=%" PRIu32,
           session_id);
  return ESP_OK;
}

static esp_err_t initialize_tts(tts_playback_resources_t *resources,
                                uint32_t session_id) {
  ESP_LOGI(TAG, "ESP-TTS 初始化开始: session=%" PRIu32, session_id);
  resources->voice = esp_tts_voice_set_init(&esp_tts_voice_xiaole,
                                             (void *)resources->voice_data_mapping);
  if (resources->voice == NULL) {
    ESP_LOGE(TAG, "ESP-TTS 初始化失败: session=%" PRIu32 " 原因=voice set 创建失败",
             session_id);
    return ESP_FAIL;
  }
  resources->tts = esp_tts_create(resources->voice);
  if (resources->tts == NULL) {
    ESP_LOGE(TAG, "ESP-TTS 初始化失败: session=%" PRIu32 " 原因=tts handle 创建失败",
             session_id);
    return ESP_FAIL;
  }
  log_resource_snapshot("tts_initialized", session_id);
  ESP_LOGI(TAG, "ESP-TTS 初始化完成: session=%" PRIu32, session_id);
  return ESP_OK;
}

static esp_err_t write_stereo_pcm(i2s_chan_handle_t speaker_channel,
                                  const short *mono_pcm, int mono_samples,
                                  gpio_num_t stop_button_pin,
                                  playback_session_t *session,
                                  uint32_t session_id, size_t *mono_bytes,
                                  size_t *stereo_bytes) {
  int16_t stereo_pcm[kStereoFramesPerWrite * 2];
  int sample_offset = 0;
  while (sample_offset < mono_samples) {
    const playback_stop_request_result_t stop_result =
        gpio_get_level(stop_button_pin) == 0
            ? playback_session_request_stop(session)
            : PLAYBACK_STOP_REQUEST_NONE;
    if (stop_result == PLAYBACK_STOP_REQUEST_ACCEPTED) {
      ESP_LOGI(TAG, "停止请求已接受: session=%" PRIu32 " sample_offset=%d",
               session_id, sample_offset);
    }
    if (session->state == PLAYBACK_SESSION_STOP_REQUESTED) {
      return ESP_ERR_INVALID_STATE;
    }

    const int samples_this_write =
        mono_samples - sample_offset > (int)kStereoFramesPerWrite
            ? (int)kStereoFramesPerWrite
            : mono_samples - sample_offset;
    for (int index = 0; index < samples_this_write; ++index) {
      const int16_t sample = mono_pcm[sample_offset + index];
      stereo_pcm[index * 2] = sample;
      stereo_pcm[index * 2 + 1] = sample;
    }

    const size_t expected_bytes = (size_t)samples_this_write * sizeof(stereo_pcm[0]) * 2;
    size_t bytes_written = 0;
    const esp_err_t err = i2s_channel_write(speaker_channel, stereo_pcm,
                                            expected_bytes, &bytes_written,
                                            kI2sWriteTimeout);
    if (err != ESP_OK || bytes_written != expected_bytes) {
      ESP_LOGE(TAG,
               "I2S PCM 写入失败: session=%" PRIu32
               " error=%s expected=%u actual=%u",
               session_id, esp_err_to_name(err), (unsigned)expected_bytes,
               (unsigned)bytes_written);
      return err == ESP_OK ? ESP_ERR_TIMEOUT : err;
    }
    *mono_bytes += (size_t)samples_this_write * sizeof(*mono_pcm);
    *stereo_bytes += bytes_written;
    sample_offset += samples_this_write;
  }
  return ESP_OK;
}

static esp_err_t cleanup_resources(tts_playback_resources_t *resources,
                                   i2s_chan_handle_t speaker_channel,
                                   uint32_t session_id) {
  ESP_LOGI(TAG, "播放资源清理开始: session=%" PRIu32, session_id);
  esp_err_t cleanup_err = ESP_OK;
  if (resources->i2s_enabled) {
    const esp_err_t err = i2s_channel_disable(speaker_channel);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "I2S 停用失败: session=%" PRIu32 " error=%s", session_id,
               esp_err_to_name(err));
      cleanup_err = err;
    }
  }
  if (resources->tts != NULL) {
    esp_tts_stream_reset(resources->tts);
    esp_tts_destroy(resources->tts);
  }
  if (resources->voice != NULL) {
    esp_tts_voice_set_free(resources->voice);
  }
  if (resources->voice_data_mapping != NULL) {
    esp_partition_munmap(resources->voice_data_mapping_handle);
  }
  log_resource_snapshot("playback_cleaned", session_id);
  ESP_LOGI(TAG, "播放资源清理完成: session=%" PRIu32 " error=%s", session_id,
           esp_err_to_name(cleanup_err));
  return cleanup_err;
}

esp_err_t tts_playback_run_fixed_text(i2s_chan_handle_t speaker_channel,
                                      gpio_num_t stop_button_pin,
                                      const char *text) {
  const uint32_t session_id = next_session_id++;
  const size_t text_bytes = text == NULL ? 0 : strlen(text);
  ESP_LOGI(TAG, "固定文本播放开始: session=%" PRIu32 " text_bytes=%u", session_id,
           (unsigned)text_bytes);
  if (speaker_channel == NULL || text == NULL || text_bytes == 0) {
    ESP_LOGW(TAG,
             "固定文本播放提前结束: session=%" PRIu32 " 原因=播放参数无效",
             session_id);
    return ESP_ERR_INVALID_ARG;
  }

  playback_session_t session;
  playback_session_init(&session);
  tts_playback_resources_t resources = {0};
  bool first_pcm_reported = false;
  size_t mono_bytes = 0;
  size_t stereo_bytes = 0;
  size_t stream_blocks = 0;
  esp_err_t result = map_and_verify_voice_data(&resources, session_id);
  if (result != ESP_OK) {
    goto cleanup;
  }
  result = initialize_tts(&resources, session_id);
  if (result != ESP_OK) {
    goto cleanup;
  }
  if (esp_tts_parse_chinese(resources.tts, text) != 1) {
    ESP_LOGE(TAG, "中文文本解析失败: session=%" PRIu32, session_id);
    result = ESP_FAIL;
    goto cleanup;
  }
  result = i2s_channel_enable(speaker_channel);
  if (result != ESP_OK) {
    ESP_LOGE(TAG, "I2S 启用失败: session=%" PRIu32 " error=%s", session_id,
             esp_err_to_name(result));
    goto cleanup;
  }
  resources.i2s_enabled = true;
  if (!playback_session_start(&session)) {
    ESP_LOGE(TAG, "播放会话开始失败: session=%" PRIu32, session_id);
    result = ESP_ERR_INVALID_STATE;
    goto cleanup;
  }

  const int64_t started_at_us = esp_timer_get_time();
  ESP_LOGI(TAG, "播放 STARTED: session=%" PRIu32 " text_bytes=%u", session_id,
           (unsigned)text_bytes);
  while (session.state == PLAYBACK_SESSION_PLAYING) {
    if (gpio_get_level(stop_button_pin) == 0) {
      const playback_stop_request_result_t stop_result =
          playback_session_request_stop(&session);
      if (stop_result == PLAYBACK_STOP_REQUEST_ACCEPTED) {
        ESP_LOGI(TAG, "停止请求已接受: session=%" PRIu32 " source=gpio18",
                 session_id);
      }
      break;
    }

    int sample_count = 0;
    short *mono_pcm = esp_tts_stream_play(resources.tts, &sample_count, kSpeechSpeed);
    if (sample_count == 0) {
      ESP_LOGI(TAG,
               "ESP-TTS 流自然结束: session=%" PRIu32
               " PCM 指针不作为结束状态判断",
               session_id);
      break;
    }
    if (mono_pcm == NULL || sample_count < 0) {
      ESP_LOGE(TAG,
               "ESP-TTS PCM 获取失败: session=%" PRIu32 " samples=%d pointer=%p",
               session_id, sample_count, mono_pcm);
      result = ESP_FAIL;
      break;
    }

    ++stream_blocks;
    result = write_stereo_pcm(speaker_channel, mono_pcm, sample_count,
                              stop_button_pin, &session, session_id,
                              &mono_bytes, &stereo_bytes);
    if (session.state == PLAYBACK_SESSION_STOP_REQUESTED) {
      break;
    }
    if (result != ESP_OK) {
      break;
    }
    if (!first_pcm_reported) {
      first_pcm_reported = true;
      ESP_LOGI(TAG,
               "播放 FIRST_PCM: session=%" PRIu32 " latency_ms=%" PRId64,
               session_id, (esp_timer_get_time() - started_at_us) / 1000);
    }
  }

cleanup:
  if (session.state == PLAYBACK_SESSION_STOP_REQUESTED) {
    result = ESP_OK;
  } else if (result == ESP_OK && session.state == PLAYBACK_SESSION_PLAYING) {
    if (!playback_session_finish(&session)) {
      result = ESP_FAIL;
    }
  } else if (result != ESP_OK) {
    playback_session_fail(&session);
  }

  const esp_err_t cleanup_err = cleanup_resources(&resources, speaker_channel, session_id);
  if (cleanup_err != ESP_OK && result == ESP_OK) {
    result = cleanup_err;
    playback_session_fail(&session);
  }
  if (session.state == PLAYBACK_SESSION_STOP_REQUESTED) {
    if (!playback_session_finish(&session)) {
      result = ESP_FAIL;
      playback_session_fail(&session);
    }
  }

  if (result == ESP_OK && session.state == PLAYBACK_SESSION_COMPLETED) {
    ESP_LOGI(TAG,
             "播放 COMPLETED: session=%" PRIu32 " blocks=%u mono_bytes=%u"
             " stereo_bytes=%u first_pcm=%s",
             session_id, (unsigned)stream_blocks, (unsigned)mono_bytes,
             (unsigned)stereo_bytes, first_pcm_reported ? "yes" : "no");
  } else if (result == ESP_OK && session.state == PLAYBACK_SESSION_STOPPED) {
    ESP_LOGI(TAG,
             "播放 STOPPED: session=%" PRIu32 " blocks=%u mono_bytes=%u"
             " stereo_bytes=%u",
             session_id, (unsigned)stream_blocks, (unsigned)mono_bytes,
             (unsigned)stereo_bytes);
  } else {
    ESP_LOGE(TAG, "播放 ERROR: session=%" PRIu32 " error=%s state=%d", session_id,
             esp_err_to_name(result), session.state);
  }
  return result;
}
