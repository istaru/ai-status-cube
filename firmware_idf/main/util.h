#pragma once

// Arduino → ESP-IDF 小工具桥。迁移期让 UI 代码的调用点少动，最终形态
// 建议逐步改为直接使用 esp_timer_get_time() / vTaskDelay()。
// 仅提供 UI 移植实际用到的两个名字：millis() 与 delay(ms)。

#include <stdint.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static inline uint32_t millis(void) {
  return (uint32_t)(esp_timer_get_time() / 1000);
}

static inline void delay(uint32_t ms) {
  vTaskDelay(pdMS_TO_TICKS(ms));
}
