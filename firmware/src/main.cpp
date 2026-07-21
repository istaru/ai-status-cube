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
#include "ota.h"
#include "pages/page_ota.h"

#define ANY_DEMO (LEDBAR_DEMO || FACE_DEMO || OVERVIEW_DEMO || CHAT_DEMO || \
                  CNFONT_DEMO || SAVER_DEMO || OVERLAYS_DEMO)


// 开机定格封顶：上电后最多等采集器首帧这么久，到点淡出、落回等待页。
// 正常冷启动（WiFi 握手几秒 + daemon 首帧）远够用，见 CONTEXT.md「开机动画」。
static const uint32_t kBootHoldCapMs = 15000;

static TemporaryBrowsing temporaryBrowsing;
static LvglStateFrameRenderer frameRenderer;
static SerialStateFrameLog frameLog;
static StateFrameConsumer frameConsumer(frameRenderer, &frameLog);
static PageId automaticPage = PG_SAVER;

// 开机动画定格期间为 true：此时收到的帧照常渲染，但节日彩蛋要押后补播
static bool bootHolding = false;
static bool bootFrameAccepted = false;
static uint8_t bootDateMonth = 0;
static uint8_t bootDateDay = 0;

// 收一帧并消费掉。setup() 的开机定格与 loop() 共用这一段：定格期间收到的首帧
// 必须当场渲染进页面，幕布掀开时背后才是完整画面，不会闪一下空页。
static ConnectionPhase pumpFrame(uint32_t nowMs) {
  String rawFrame;
  ConnectionPhase connection = connectionPoll(nowMs, rawFrame);
  if (rawFrame.length() == 0) return connection;

  FrameConsumeResult result = frameConsumer.consume(rawFrame.c_str());
  connectionReportFrame(result.accepted, nowMs);
  if (!result.accepted) {
    Serial.printf("[state-frame] 拒绝状态帧：%s\n", frameRejectReasonName(result.rejectReason));
    return connection;
  }

  automaticPage = result.automaticPage;
  if (result.hasFirmware) {
    OtaOffer offer;
    offer.sha256 = result.firmwareSha;
    offer.version = result.firmwareVersion;
    offer.size = result.firmwareSize;
    offer.port = result.firmwarePort;
    offer.path = result.firmwarePath;
    otaOffer(offer);
  }
  if (bootHolding) {
    // 这里不能直接调 bootNoteDate：它补播彩蛋时自己也要阻塞放一遍开机动画，
    // 而我们此刻正站在开机动画的定格循环里，会套娃。记下日期，等收尾后再补。
    bootFrameAccepted = true;
    bootDateMonth = result.dateMonth;
    bootDateDay = result.dateDay;
#if !ANY_DEMO
    showPage(automaticPage);  // 幕布还盖着，切页不可见；掀开即是真数据
#endif
  } else {
    // 帧里带日期：变化才落 NVS；今天是彩蛋日则补播一次彩蛋色开机动画
    bootNoteDate(result.dateMonth, result.dateDay);
  }
  return connectionPoll(nowMs, rawFrame);
}

// 开机定格的退出条件：首帧到手就掀幕布；要配网则立刻让路——配网门户只能在
// loop() 里起（见下方 provisioningRequested），赖在 setup() 里不走等于变砖。
static bool bootShouldRelease() {
  pumpFrame(millis());
  return bootFrameAccepted || provisioningRequested();
}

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
  Serial.println("\n[boot] YOY firmware");
  Serial.printf("[dbg] pins: MOSI=%d SCLK=%d CS=%d DC=%d RST=%d BL=%d\n",
                TFT_MOSI, TFT_SCLK, TFT_CS, TFT_DC, TFT_RST, TFT_BL);
  Serial.flush();
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  // 先结算上一次升级：判定是升成功了还是回滚了、维护尝试计数与黑名单。
  // 必须在联网之前——它只读 NVS 和分区状态，不依赖网络（ADR-0005）。
  otaBoot();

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

  // 先起网再放动画：开机动画的定格阶段就是在等采集器首帧，两件事并成一件。
  connectionStart();
  // 下载阻塞几十秒，期间靠这个泵让升级页继续动
  otaSetProgressPump([]() { otaPageUpdate(); lv_timer_handler(); });
  uint32_t bootStartMs = millis();
  bootHolding = true;
  playBootFromLastSeenDate(bootShouldRelease, kBootHoldCapMs);
  bootHolding = false;
  // 采集耗时只走串口，不上屏——开机封面上不摆技术细节
  Serial.printf("[boot] 开机动画耗时 %lums，首帧%s\n",
                (unsigned long)(millis() - bootStartMs),
                bootFrameAccepted ? "已到" : "未到（超时或转配网，落回等待页）");
  bootNoteDate(bootDateMonth, bootDateDay);  // 押后的彩蛋补播（没帧则是 0，直接返回）
}

void loop() {
#if !ANY_DEMO
  // 配网请求（网络任务连不上 3 次 / 长按按钮）：在持有 LVGL 的这里进入门户
  if (provisioningRequested()) provisioningRun();  // 不返回，配网完自动重启
#endif
  uint32_t nowMs = millis();
  otaTick(nowMs, connectionIp().length() > 0);
  ConnectionPhase connection = pumpFrame(nowMs);
#if !ANY_DEMO
  // 升级页压过一切，包括等待页：这几十秒里唯一该看到的就是进度和「别拔电」。
  // 失败态也走这里，停留几秒后 otaTick 会自己放行回正常页面。
  if (otaPhase() != OtaPhase::Idle) {
    showPage(PG_OTA);
    otaPageUpdate();
    lv_timer_handler();
    delay(5);
    return;
  }
  if (connection != ConnectionPhase::Healthy) {
    if (curPage != PG_WAIT) {
      overlaysUpdate(OverlayFrame{});
      frameRenderer.renderStatus(SystemStatusFrame{});
      frameRenderer.renderWeather(WeatherStatusFrame{});
    }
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
