// AI 状态摆件 · 最小验证固件
// 主循环：setup → loop 仅做接线与节拍。全部渲染逻辑分布在独立模块中：
//   face/led_bar → 组件；page_* → 各页面；overlays → 覆盖层；boot → 开机动画；
//   lvgl_setup → LVGL 驱动；network → WiFi/UDP/TCP。

#include <WiFi.h>
#include <WiFiUdp.h>
#include <TFT_eSPI.h>
#include <ArduinoJson.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include "secrets.h"
#include "colors.h"
#include "lvgl_setup.h"
#include "network.h"
#include "boot.h"
#include "overlays.h"
#include "router.h"

#define ANY_DEMO (LEDBAR_DEMO || FACE_DEMO || OVERVIEW_DEMO || CHAT_DEMO || \
                  SYSTEM_DEMO || CNFONT_DEMO || CLOCK_DEMO || SAVER_DEMO || OVERLAYS_DEMO)


static const uint32_t LINK_TIMEOUT_MS = 30 * 1000;
static const int PAGE_WAIT = -1;

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("\n[boot] AICUBE firmware");
  Serial.printf("[dbg] pins: MOSI=%d SCLK=%d CS=%d DC=%d RST=%d BL=%d\n",
                TFT_MOSI, TFT_SCLK, TFT_CS, TFT_DC, TFT_RST, TFT_BL);
  Serial.flush();

  tft.init();
  tft.setRotation(1);
  backlightInit();

  lvglInit();
#if !ANY_DEMO
  buildUi(lv_scr_act());
#endif
  playBoot();

  wifiEnsure();
  udp.begin(8464);
}

void loop() {
  wifiEnsure();
  if (!tcp.connected()) {
    discoverAndConnect();
  } else {
    pumpTcp();
  }
#if !ANY_DEMO
  if (!hasFrame || millis() - lastFrameMs > LINK_TIMEOUT_MS) {
    if (hasFrame) hasFrame = false;
    if (curPage != PAGE_WAIT)
      overlaysUpdate(JsonObjectConst(), 100);
    showPage(PAGE_WAIT);
    waitingUpdate();
  }
#endif
  lv_timer_handler();
  delay(5);
}
