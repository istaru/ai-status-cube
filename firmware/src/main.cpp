// AI 状态摆件 · 最小验证固件
// 主循环：setup → loop 仅做接线与节拍。全部渲染逻辑分布在独立模块中：
//   face/led_bar → 组件；page_* → 各页面；overlays → 覆盖层；boot → 开机动画；
//   lvgl_setup → LVGL 驱动；network → WiFi/UDP/TCP。

#include <TFT_eSPI.h>
#include <ArduinoJson.h>
#include <lvgl.h>
#include "lvgl_setup.h"
#include "network.h"
#include "boot.h"
#include "overlays.h"
#include "router.h"
#include "button_navigation.h"

#define ANY_DEMO (LEDBAR_DEMO || FACE_DEMO || OVERVIEW_DEMO || CHAT_DEMO || \
                  SYSTEM_DEMO || CNFONT_DEMO || CLOCK_DEMO || SAVER_DEMO || OVERLAYS_DEMO)


static ButtonNavigation buttonNavigation;
static JsonDocument frame;

static void handleNavigationAction(NavigationAction action) {
  switch (action) {
    case NavigationAction::ShowClock:
      Serial.println("[button] 临时浏览：时钟页");
      showTemporaryPage(PG_CLOCK);
      break;
    case NavigationAction::ShowOverview:
      Serial.println("[button] 临时浏览：总览页");
      showTemporaryPage(PG_OVERVIEW);
      break;
    case NavigationAction::ShowSystem:
      Serial.println("[button] 临时浏览：系统页");
      showTemporaryPage(PG_SYSTEM);
      break;
    case NavigationAction::ResumeAutomatic:
      Serial.println("[button] 临时浏览超时，恢复自动展示");
      resumeAutomaticPage();
      break;
    case NavigationAction::DoubleClick:
      Serial.println("[button] 已识别双击；静音功能待实现");
      break;
    case NavigationAction::LongPress:
      Serial.println("[button] 已识别长按；重新配网功能待实现");
      break;
    case NavigationAction::None:
      break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("\n[boot] AICUBE firmware");
  Serial.printf("[dbg] pins: MOSI=%d SCLK=%d CS=%d DC=%d RST=%d BL=%d\n",
                TFT_MOSI, TFT_SCLK, TFT_CS, TFT_DC, TFT_RST, TFT_BL);
  Serial.flush();
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  tft.init();
  tft.setRotation(1);
  backlightInit();

  lvglInit();
#if !ANY_DEMO
  buildUi(lv_scr_act());
#endif
  playBoot();

  connectionStart();
}

void loop() {
  uint32_t nowMs = millis();
  String rawFrame;
  ConnectionPhase connection = connectionPoll(nowMs, rawFrame);
  if (rawFrame.length() > 0) {
    DeserializationError error = deserializeJson(frame, rawFrame);
    bool valid = !error;
    bool accepted = connectionReportFrame(valid, nowMs);
    if (accepted) {
      applyFrame(frame);
      connection = ConnectionPhase::Healthy;
    } else {
      Serial.printf("[connection] JSON 解析失败：%s\n", error.c_str());
    }
  }
#if !ANY_DEMO
  if (connection != ConnectionPhase::Healthy) {
    if (curPage != PG_WAIT)
      overlaysUpdate(JsonObjectConst(), 100);
    showPage(PG_WAIT);
    const char *reason = connection == ConnectionPhase::ConnectingWifi
        ? "\xE8\xBF\x9E\xE6\x8E\xA5 WiFi"
        : connection == ConnectionPhase::WaitingData
        ? "\xE7\xAD\x89\xE5\xBE\x85\xE6\x95\xB0\xE6\x8D\xAE"
        : "\xE5\xAF\xBB\xE6\x89\xBE\xE9\x87\x87\xE9\x9B\x86\xE5\x99\xA8";
    String ip = connectionIp();
    waitingUpdate(reason, ip.length() ? ("IP " + ip).c_str() : "WiFi");
  }
  bool interrupted = connection != ConnectionPhase::Healthy || automaticPageIsChat();
  NavigationAction action = buttonNavigation.update(
      nowMs, digitalRead(PIN_BUTTON) == LOW, interrupted);
  handleNavigationAction(action);
#endif
  lv_timer_handler();
  delay(5);
}
