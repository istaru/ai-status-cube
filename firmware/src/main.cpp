// AI 状态摆件 · 最小验证固件
// 主循环：setup → loop 仅做接线与节拍。全部渲染逻辑分布在独立模块中：
//   face/led_bar → 组件；page_* → 各页面；overlays → 覆盖层；boot → 开机动画；
//   lvgl_setup → LVGL 驱动；network → WiFi/UDP/TCP。

#include <TFT_eSPI.h>
#include <lvgl.h>
#include "lvgl_setup.h"
#include "network/network.h"
#include "components/boot.h"
#include "components/overlays.h"
#include "router.h"
#include "temporary_browsing.h"
#include "state_frame_consumer.h"
#include "state_frame_render_adapter.h"
#include "network/wifi_provisioning.h"

#define ANY_DEMO (LEDBAR_DEMO || FACE_DEMO || OVERVIEW_DEMO || CHAT_DEMO || \
                  SYSTEM_DEMO || CNFONT_DEMO || CLOCK_DEMO || SAVER_DEMO || OVERLAYS_DEMO)


static TemporaryBrowsing temporaryBrowsing;
static LvglStateFrameRenderer frameRenderer;
static SerialStateFrameLog frameLog;
static StateFrameConsumer frameConsumer(frameRenderer, &frameLog);
static PageId automaticPage = PG_OVERVIEW;

static void handleButtonEvent(ButtonEvent event) {
  switch (event) {
    case ButtonEvent::MuteRequested:
      Serial.println("[button] 已识别双击；静音功能待实现");
      break;
    case ButtonEvent::ReconfigureRequested:
      Serial.println("[button] 已识别长按，进入重新配网");
      provisioningRequest();
      break;
    case ButtonEvent::None:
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

  // 上电时按住按钮 ≥1 秒 → 强制进入配网（换 WiFi 的手动入口，E1）
  bool forcePortal = digitalRead(PIN_BUTTON) == LOW;
  for (int i = 0; forcePortal && i < 20; i++) {
    delay(50);
    forcePortal = digitalRead(PIN_BUTTON) == LOW;
  }

  tft.init();
  tft.setRotation(1);
  backlightInit();

  lvglInit();
#if !ANY_DEMO
  buildUi(lv_scr_act());
  if (forcePortal) provisioningRun();  // 不返回，配网完自动重启
#endif
  playBoot();

  connectionStart();
}

void loop() {
#if !ANY_DEMO
  // 配网请求（网络任务连不上 3 次 / 长按按钮）：在持有 LVGL 的这里进入门户
  if (provisioningRequested()) provisioningRun();  // 不返回，配网完自动重启
#endif
  uint32_t nowMs = millis();
  String rawFrame;
  ConnectionPhase connection = connectionPoll(nowMs, rawFrame);
  if (rawFrame.length() > 0) {
    FrameConsumeResult result = frameConsumer.consume(rawFrame.c_str());
    connectionReportFrame(result.accepted, nowMs);
    if (result.accepted) {
      automaticPage = result.automaticPage;
      connection = connectionPoll(nowMs, rawFrame);
    } else {
      Serial.printf("[state-frame] 拒绝状态帧：%s\n", frameRejectReasonName(result.rejectReason));
    }
  }
#if !ANY_DEMO
  if (connection != ConnectionPhase::Healthy) {
    if (curPage != PG_WAIT)
      overlaysUpdate(OverlayFrame{});
    showPage(PG_WAIT);
    const char *reason = connection == ConnectionPhase::ConnectingWifi
        ? "\xE8\xBF\x9E\xE6\x8E\xA5 WiFi"
        : connection == ConnectionPhase::WaitingData
        ? "\xE7\xAD\x89\xE5\xBE\x85\xE6\x95\xB0\xE6\x8D\xAE"
        : "\xE5\xAF\xBB\xE6\x89\xBE\xE9\x87\x87\xE9\x9B\x86\xE5\x99\xA8";
    String ip = connectionIp();
    waitingUpdate(reason, ip.length() ? ("IP " + ip).c_str() : "WiFi");
  }
  BrowseInterrupt interrupt = connection != ConnectionPhase::Healthy
      ? BrowseInterrupt::Connection
      : automaticPage == PG_CHAT ? BrowseInterrupt::Chat : BrowseInterrupt::None;
  BrowseOutput display = temporaryBrowsing.update({
      nowMs, digitalRead(PIN_BUTTON) == LOW, automaticPage, interrupt});
  handleButtonEvent(display.event);
  showPage(display.page);
#endif
  lv_timer_handler();
  delay(5);
}
