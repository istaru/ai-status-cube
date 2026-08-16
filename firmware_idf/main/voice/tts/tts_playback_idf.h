#pragma once

#include <stdbool.h>

#include "driver/i2s.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// 端侧语音合成播放 seam（POC tts_playback_idf 迁移，legacy I2S 适配版）。
// speaker_port：主固件 legacy I2S1 端口（I2S_NUM_1），驱动已由 voice_audio 安装。
// stop_requested：播放循环每个分块边界检查；置 true 即请求停止（双击/打断）。
// text：UTF-8 中文文本，一次会话完整合成播放。
// stopped_out（可空）：true=被用户停止（STOPPED），false=自然完成/出错。
esp_err_t tts_playback_run_fixed_text(i2s_port_t speaker_port,
                                      const volatile bool *stop_requested,
                                      const char *text,
                                      bool *stopped_out);

#ifdef __cplusplus
}
#endif
