// YOY aicube ESP-IDF 深度原生迁移 · 阶段 1（显示点亮）
// app_main：显示驱动 → LVGL → 页面框架 → 开机动画（P1 无网络，hold 恒 false，
// 播满 holdCap 落回等待页）。网络/语音/OTA 在阶段 2-5 逐个接入。

#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "lvgl.h"
#include "display.h"
#include "util.h"
#include "ui/lvgl_setup.h"
#include "ui/router.h"
#include "ui/components/boot.h"

static const char *TAG = "aicube-idf";

// LVGL 时基：esp_timer 每 1ms 喂一次 lv_tick_inc。
static void lvTickCb(void *arg) {
  lv_tick_inc(1);
}

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "YOY aicube ESP-IDF 迁移（阶段 1 显示点亮）");

  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ret = nvs_flash_init();
  }
  ESP_ERROR_CHECK(ret);

  displayInit();        // esp_lcd ST7789 + 背光
  lvglInit();           // LVGL 驱动注册（flush/tick/缓冲）
  buildUi(lv_scr_act());
  showPage(PG_WAIT);
  waitingUpdate("等待数据", "阶段 1 · 显示点亮");

  const esp_timer_create_args_t tick_args = {
      .callback = lvTickCb,
      .name = "lv-tick",
  };
  esp_timer_handle_t lvTickTimer = NULL;
  ESP_ERROR_CHECK(esp_timer_create(&tick_args, &lvTickTimer));
  ESP_ERROR_CHECK(esp_timer_start_periodic(lvTickTimer, 1000));

  // P1 无网络：BootHoldFn 恒 false，开机动画播满 holdCap 再淡出。
  // 阶段 2 接入网络后换成真 bootShouldRelease（首帧即掀幕布）。
  static const uint32_t kBootHoldCapMs = 6000;
  playBootFromLastSeenDate([]() -> bool { return false; }, kBootHoldCapMs);

  ESP_LOGI(TAG, "开机动画结束，进入等待页循环");
  for (;;) {
    lv_timer_handler();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
