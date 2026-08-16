// AI 状态摆件 · 最小验证固件
// 主循环：setup → loop 仅做接线与节拍。全部渲染逻辑分布在独立模块中：
//   face/led_bar → 组件；page_* → 各页面；overlays → 覆盖层；boot → 开机动画；
//   lvgl_setup → LVGL 驱动；network → WiFi/UDP/TCP。

#include <TFT_eSPI.h>
#include <lvgl.h>
#include "lvgl_setup.h"
#include "network/aicube_network.h"
#include "components/boot.h"
#include "components/overlays.h"
#include "router.h"
#include "temporary_browsing.h"
#include "state_frame_consumer.h"
#include "state_frame_render_adapter.h"
#include "network/wifi_provisioning.h"
#include "ota.h"
#include "pages/page_arbiter.h"
#include "pages/page_ota.h"
#include "pages/page_chat.h"
#include "voice/chat_tts_trigger.h"
#include "voice/voice_audio.h"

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

// 待发起的升级：帧里带 firmware 字段时只记在这儿，不当场开下载。理由见 serviceOta()
static bool otaPending = false;
static OtaOffer otaPendingOffer;
static VoiceAudioCapture voiceAudio;
static ChatTtsTrigger chatTtsTrigger;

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

  if (result.hasSpeakerTest) {
    if (voiceAudio.requestSpeakerTest(result.speakerTestId)) chatShowSpeakerTestStatus("喇叭测试准备中");
  }

  // 方案 A：比对最新 assistant 行，发现新的可播回答就投递给端侧 TTS。
  // bootHolding 守卫：开机定格期间不触发，避免幕布下先出声。
  if (!bootHolding && result.hasNewestAssistantText) {
    if (chatTtsTrigger.update(result.newestAssistantText, result.newestAssistantTextBytes)) {
      voiceAudio.requestTts(result.newestAssistantText);
    }
  }

  automaticPage = result.automaticPage;
  if (result.hasFirmware) {
    otaPendingOffer = result.firmware;  // 自带存储，出了 consume() 依然有效
    otaPending = true;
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

// 把暂存的 offer 真正发起。必须单独一步、且只在这两个地方调（开机动画收尾之后、
// loop() 里），不能塞回 pumpFrame()：otaOffer() 一旦决定升就阻塞到装完，而
// pumpFrame() 在开机定格期间也会跑——那时开机动画的幕布还挂在 lv_layer_top()
// 上盖着整屏，升级页画得再对也一个像素都看不见，用户只会看到 YOY 字标定住
// 几十秒然后设备自己重启。等幕布撤了再发起，升级页才真的接管得到屏幕。
static void serviceOta() {
  if (!otaPending) return;
  otaPending = false;
  // 不要在每帧这里停合成播报：daemon 帧常驻 firmware 字段会让本函数每帧执行，
  // 无条件 stopTts 会把刚排队的回答在下一帧取消。停播放到 uiHook（下载真正开始）里。
  otaOffer(otaPendingOffer);  // 要不要升由它自己判；真开下载时回调 uiHook 接管屏幕
}

// 等待页上那行「为什么还没画面」。源码里一律写 \x 转义而不是直接落中文字面量，
// 与固件其余各处保持一致（见 ota.cpp / page_ota.cpp）。
static const char *connectionReasonText(ConnectionPhase connection) {
  switch (connection) {
    case ConnectionPhase::ConnectingWifi:
      return "\xE8\xBF\x9E\xE6\x8E\xA5 WiFi";  // 连接 WiFi
    case ConnectionPhase::WaitingData:
      return "\xE7\xAD\x89\xE5\xBE\x85\xE6\x95\xB0\xE6\x8D\xAE";  // 等待数据
    default:
      return "\xE5\xAF\xBB\xE6\x89\xBE\xE9\x87\x87\xE9\x9B\x86\xE5\x99\xA8";  // 寻找采集器
  }
}

static void handleButtonEvent(ButtonEvent event) {
  switch (event) {
    case ButtonEvent::MuteRequested:
      voiceAudio.stopSpeakerTest();
      voiceAudio.stopTts();
      Serial.println("[button] 已识别双击；请求停止喇叭测试与合成播报");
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
  voiceAudio.begin();
#if !ANY_DEMO
  // 升级期间屏幕归 ota 管：它决定什么时候接管（下载一开始就接管，不等下一轮
  // loop）、什么时候刷新。切页放在钩子里而不是 loop 的轮询里，是因为下载整段
  // 阻塞在 otaOffer() 内，loop 那时根本转不到。
  otaSetUiHook([]() {
    voiceAudio.stopTts();  // 下载真正开始时才停合成播报，下载期间喇叭别还响着
    showPage(PG_OTA); otaPageUpdate(); lv_timer_handler();
  });
#endif
  uint32_t bootStartMs = millis();
  bootHolding = true;
  playBootFromLastSeenDate(bootShouldRelease, kBootHoldCapMs);
  bootHolding = false;
  // 采集耗时只走串口，不上屏——开机封面上不摆技术细节
  Serial.printf("[boot] 开机动画耗时 %lums，首帧%s\n",
                (unsigned long)(millis() - bootStartMs),
                bootFrameAccepted ? "已到" : "未到（超时或转配网，落回等待页）");
  bootNoteDate(bootDateMonth, bootDateDay);  // 押后的彩蛋补播（没帧则是 0，直接返回）
  // 幕布已撤，屏幕空出来了——开机首帧就带新固件的话，这才是发得起下载的时刻
  serviceOta();
}

void loop() {
#if !ANY_DEMO
  // 配网请求（网络任务连不上 3 次 / 长按按钮）：在持有 LVGL 的这里进入门户
  if (provisioningRequested()) provisioningRun();  // 不返回，配网完自动重启
#endif
  uint32_t nowMs = millis();
  if (voiceAudio.takeWakeEvent()) {
    // LVGL 只在主循环线程操作；语音任务只投递事件。
    // 对话页摁住多久由 temporaryBrowsing 决定，这里只投递事件。
    temporaryBrowsing.holdChat(nowMs);
    chatShowWakePrompt();
    Serial.println("[voice] 已切换 AI 对话界面，等待语音输入");
  }
  bool speakerTestStopped = false;
  if (voiceAudio.takeSpeakerTestFinished(speakerTestStopped)) {
    chatShowSpeakerTestStatus(speakerTestStopped ? "喇叭测试已停止" : "喇叭测试播放完成");
  }
  bool ttsStopped = false;
  if (voiceAudio.takeTtsFinished(ttsStopped)) {
    Serial.printf("[tts] 合成播放结束：%s\n", ttsStopped ? "已停止" : "播放完成");
  }
  if (Serial.available()) {
    const char command = static_cast<char>(Serial.read());
    if (command == 'v' || command == 'V') voiceAudio.requestCapture();
    if (command == 'p' || command == 'P') voiceAudio.requestPrompt();
    if (command == 'w' || command == 'W') voiceAudio.requestWakeTest();
  }
  otaTick(nowMs, connectionIp().length() > 0);
  ConnectionPhase connection = pumpFrame(nowMs);
  serviceOta();
#if !ANY_DEMO
  bool otaActive = otaPhase() != OtaPhase::Idle;

  // 升级期间不采按钮：屏幕已经归升级页，这几十秒里按出来的页没地方去，
  // 攒进临时浏览的状态机里只会等升级完再莫名其妙地弹出来。
  BrowseOutput display{curPage, ButtonEvent::None};
  if (!otaActive) {
    BrowseInterrupt interrupt = connection != ConnectionPhase::Healthy
        ? BrowseInterrupt::Connection
        : automaticPage == PG_CHAT ? BrowseInterrupt::Chat : BrowseInterrupt::None;
    display = temporaryBrowsing.update({
        nowMs, digitalRead(PIN_BUTTON) == LOW, automaticPage, interrupt,
        voiceAudio.speakerTestPlaying() || voiceAudio.ttsPlaying()});
    handleButtonEvent(display.event);
  }

  // 先裁决该显示哪一页，再按结果备料，最后只切一次页。优先级本身住在
  // pages/page_arbiter.h，不再靠这里的书写顺序表达。
  PageId page = arbitratePage({otaActive, connection == ConnectionPhase::Healthy,
                               display.page});
  if (page == PG_OTA) {
    otaPageUpdate();
  } else if (page == PG_WAIT) {
    // 进等待页要先清掉常驻叠加层，免得失联后还挂着上一帧的天气和网速
    if (curPage != PG_WAIT) {
      overlaysUpdate(OverlayFrame{});
      frameRenderer.renderStatus(SystemStatusFrame{});
      frameRenderer.renderWeather(WeatherStatusFrame{});
    }
    String ip = connectionIp();
    waitingUpdate(connectionReasonText(connection),
                  ip.length() ? ("IP " + ip).c_str() : "WiFi");
  }
  showPage(page);
#endif
  lv_timer_handler();
  delay(5);
}

extern "C" void app_main(void) {
  initArduino();
  setup();
  for (;;) loop();
}
