#pragma once

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_err.h"

esp_err_t tts_playback_run_fixed_text(i2s_chan_handle_t speaker_channel,
                                      gpio_num_t stop_button_pin,
                                      const char *text);
