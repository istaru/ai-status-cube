#include <assert.h>
#include <string>

#include "state_frame_consumer.h"

static std::string text(TextView value) {
  return std::string(value.data, value.size);
}

class RecordingRenderer : public StateFrameRenderer {
 public:
  void renderOverview(const OverviewFrame &value) override {
    toolCount = value.toolCount;
    if (toolCount) {
      firstToolId = text(value.tools[0].id);
      firstToolWorking = value.tools[0].working;
      firstToolContext = value.tools[0].contextPercent;
    }
    overviewCalls++;
  }
  void renderWeather(const WeatherStatusFrame &value) override {
    hasWeather = value.available;
    if (hasWeather) weatherCity = text(value.weather.city);
    weatherCalls++;
  }
  void renderStatus(const SystemStatusFrame &value) override {
    statusAvailable = value.available;
    statusCpu = value.cpuPercent;
    statusCalls++;
  }
  void renderChat(const ChatFrame &value) override {
    chatLineCount = value.lineCount;
    if (chatLineCount) {
      lastChatText = text(value.lines[chatLineCount - 1].text);
      firstChatBytes = value.lines[0].text.size;
    }
    chatCalls++;
  }
  void renderSaver(TextView value) override { saverTime = text(value); saverCalls++; }
  void renderOverlay(const OverlayFrame &value) override {
    hasAlert = value.hasAlert; warning = value.warning; brightness = value.brightness;
    overlayCalls++;
  }

  size_t toolCount = 0, chatLineCount = 0, firstChatBytes = 0;
  std::string firstToolId, weatherCity, lastChatText;
  bool firstToolWorking = false, hasWeather = false, statusAvailable = false;
  bool hasAlert = false, warning = false;
  int firstToolContext = 0, statusCpu = 0, brightness = 0;
  std::string saverTime;
  int overviewCalls = 0, weatherCalls = 0, statusCalls = 0;
  int chatCalls = 0, saverCalls = 0, overlayCalls = 0;
};

class RecordingLog : public StateFrameLog {
 public:
  void truncated(const char *field, size_t original, size_t limit) override {
    lastField = field; lastOriginal = original; lastLimit = limit; calls++;
  }
  std::string lastField;
  size_t lastOriginal = 0, lastLimit = 0;
  int calls = 0;
};

int main() {
  RecordingRenderer renderer;
  RecordingLog log;
  StateFrameConsumer consumer(renderer, &log);

  FrameConsumeResult malformed = consumer.consume("{");
  assert(!malformed.accepted);
  assert(malformed.rejectReason == FrameRejectReason::InvalidJson);
  assert(renderer.overviewCalls == 0);

  FrameConsumeResult scalarRoot = consumer.consume("[]");
  assert(!scalarRoot.accepted);
  assert(scalarRoot.rejectReason == FrameRejectReason::InvalidRoot);
  assert(renderer.overviewCalls == 0);

  FrameConsumeResult wrongType = consumer.consume(R"({"type":"event","page":"clock"})");
  assert(!wrongType.accepted);
  assert(wrongType.rejectReason == FrameRejectReason::InvalidType);

  FrameConsumeResult unknownPage = consumer.consume(R"({"type":"state","page":"other"})");
  assert(!unknownPage.accepted);
  assert(unknownPage.rejectReason == FrameRejectReason::UnknownPage);

  FrameConsumeResult removedSystemPage = consumer.consume(R"({"type":"state","page":"system"})");
  assert(!removedSystemPage.accepted);
  assert(removedSystemPage.rejectReason == FrameRejectReason::UnknownPage);

  FrameConsumeResult removedClockPage = consumer.consume(R"({"type":"state","page":"clock"})");
  assert(!removedClockPage.accepted);
  assert(removedClockPage.rejectReason == FrameRejectReason::UnknownPage);

  FrameConsumeResult minimal = consumer.consume(R"({"type":"state","page":"saver","extra":"ignored"})");
  assert(minimal.accepted);
  assert(minimal.automaticPage == PG_SAVER);
  assert(minimal.truncationCount == 0);
  assert(renderer.overviewCalls == 1);
  assert(renderer.weatherCalls == 1);
  assert(renderer.statusCalls == 1);
  assert(renderer.chatCalls == 0);  // 没有 chat 字段时不触碰聊天页
  assert(renderer.saverCalls == 1);
  assert(renderer.overlayCalls == 1);
  assert(renderer.toolCount == 0);
  assert(!renderer.hasWeather);
  assert(!renderer.statusAvailable);
  assert(renderer.chatLineCount == 0);
  assert(renderer.brightness == 100);
  assert(!minimal.hasSpeakerTest);

  FrameConsumeResult speakerTest = consumer.consume(
      R"({"type":"state","page":"saver","speaker_test":{"id":"speaker-test-1","clip":"default"}})");
  assert(speakerTest.accepted && speakerTest.hasSpeakerTest);
  assert(std::string(speakerTest.speakerTestId) == "speaker-test-1");

  FrameConsumeResult nullChat = consumer.consume(R"({"type":"state","page":"saver","chat":null})");
  assert(nullChat.accepted);
  assert(renderer.chatCalls == 0);  // chat 为 null 同样不清屏，保住本地唤醒提示

  FrameConsumeResult incompleteWeather = consumer.consume(
      R"({"type":"state","page":"saver","weather":{"city":"台北"}})");
  assert(incompleteWeather.accepted);
  assert(!renderer.hasWeather);

  FrameConsumeResult emptyWeather = consumer.consume(
      R"({"type":"state","page":"saver","weather":{"city":"","desc":"多云","temp":31,"tmin":26,"tmax":33}})");
  assert(emptyWeather.accepted);
  assert(!renderer.hasWeather);

  FrameConsumeResult incompleteSystem = consumer.consume(
      R"({"type":"state","page":"saver","system":{}})");
  assert(incompleteSystem.accepted);
  assert(!renderer.statusAvailable);

  const char *full = R"({
    "type":"state","page":"overview","date":"2026年7月18日 周六",
    "date_ascii":"07-18 SAT","time":"20:15","brightness":25,
    "tools":[
      {"id":"claude","status":"working","model":"sonnet","mood":"work","context_pct":62,"sessions":2},
      {"id":"codex","status":"idle","model":"gpt-5","mood":"sleep","context_pct":10,"sessions":1},
      {"id":"grok"},{"id":"gemini"},{"id":"overflow"}
    ],
    "weather":{"city":"台北","desc":"多云","temp":31,"tmin":26,"tmax":33},
    "system":{"cpu":42,"mem":67,"down_kbps":1536,"up_kbps":256,"battery":{"pct":88}},
    "chat":{"state":"thinking","lines":[
      {"role":"user","text":"一"},{"role":"assistant","text":"二"},
      {"role":"user","text":"三"},{"role":"assistant","text":"四"},
      {"role":"user","text":"五"},{"role":"assistant","text":"六"},
      {"role":"user","text":"七"}]},
    "alert":{"level":"warn","text":"请充电"}
  })";
  FrameConsumeResult accepted = consumer.consume(full);
  assert(accepted.accepted);
  assert(accepted.automaticPage == PG_OVERVIEW);
  assert(accepted.truncationCount == 2);
  assert(renderer.toolCount == 4);
  assert(renderer.firstToolId == "claude");
  assert(renderer.firstToolWorking);
  assert(renderer.firstToolContext == 62);
  assert(renderer.hasWeather && renderer.weatherCity == "台北");
  assert(renderer.statusAvailable && renderer.statusCpu == 42);
  assert(renderer.chatLineCount == 6);
  assert(renderer.lastChatText == "六");
  assert(renderer.hasAlert && renderer.warning);
  assert(renderer.brightness == 25);

  std::string longAscii(700, 'a');
  std::string longFrame = "{\"type\":\"state\",\"page\":\"chat\",\"chat\":{\"lines\":[{\"text\":\"" + longAscii + "\"}]}}";
  FrameConsumeResult truncated = consumer.consume(longFrame.c_str());
  assert(truncated.accepted);
  assert(truncated.truncationCount == 1);
  assert(renderer.firstChatBytes == 600);
  assert(log.lastField == "chat.lines.text");
  assert(log.lastOriginal == 700 && log.lastLimit == 600);

  std::string splitUtf8(599, 'a');
  splitUtf8 += "中";
  std::string splitFrame = "{\"type\":\"state\",\"page\":\"chat\",\"chat\":{\"lines\":[{\"text\":\"" + splitUtf8 + "\"}]}}";
  FrameConsumeResult split = consumer.consume(splitFrame.c_str());
  assert(split.accepted && split.truncationCount == 1);
  assert(renderer.firstChatBytes == 599);

  const char *utf8 = R"({"type":"state","page":"chat","chat":{"lines":[{"text":"中文中文中文"}]}})";
  FrameConsumeResult utf8Result = consumer.consume(utf8);
  assert(utf8Result.accepted);
  assert(utf8Result.truncationCount == 0);
  assert(renderer.lastChatText == "中文中文中文");

  // ---- OTA 固件字段（ADR-0005）----
  // 缺字段 / null 都表示 daemon 没发布过，不是错误，帧照常接受
  FrameConsumeResult noFirmware = consumer.consume(R"({"type":"state","page":"saver"})");
  assert(noFirmware.accepted && !noFirmware.hasFirmware);
  FrameConsumeResult nullFirmware =
      consumer.consume(R"({"type":"state","page":"saver","firmware":null})");
  assert(nullFirmware.accepted && !nullFirmware.hasFirmware);

  const std::string sha(64, 'a');
  std::string base = R"({"type":"state","page":"saver","firmware":{"sha256":")";
  FrameConsumeResult good = consumer.consume(
      (base + sha + R"(","size":1799344,"version":"v0.1.0","port":8465,"path":"/firmware.bin"}})").c_str());
  assert(good.accepted && good.hasFirmware);
  assert(std::string(good.firmware.sha256) == sha);
  assert(good.firmware.size == 1799344);
  assert(good.firmware.port == 8465);
  assert(std::string(good.firmware.version) == "v0.1.0");
  assert(std::string(good.firmware.path) == "/firmware.bin");

  // SHA 长度不对就当没收到：宁可不升，也不能拿半截摘要去校验一个 1.8MB 的写入
  FrameConsumeResult shortSha = consumer.consume(
      (base + std::string(63, 'a') + R"(","size":100,"port":8465}})").c_str());
  assert(shortSha.accepted && !shortSha.hasFirmware);
  FrameConsumeResult longSha = consumer.consume(
      (base + std::string(65, 'a') + R"(","size":100,"port":8465}})").c_str());
  assert(longSha.accepted && !longSha.hasFirmware);

  // 长度对但不是十六进制也不成立：OtaOffer::valid() 认字符，不只数个数
  FrameConsumeResult badHex = consumer.consume(
      (base + std::string(64, 'z') + R"(","size":100,"port":8465}})").c_str());
  assert(badHex.accepted && !badHex.hasFirmware);

  // size / port 缺失同样不成立——没有 size 就没法给 Update.begin() 定长度
  FrameConsumeResult noSize = consumer.consume(
      (base + sha + R"(","port":8465}})").c_str());
  assert(noSize.accepted && !noSize.hasFirmware);
  FrameConsumeResult noPort = consumer.consume(
      (base + sha + R"(","size":100}})").c_str());
  assert(noPort.accepted && !noPort.hasFirmware);

  // path 可缺省，落到默认值
  FrameConsumeResult noPath = consumer.consume(
      (base + sha + R"(","size":100,"port":8465}})").c_str());
  assert(noPath.accepted && noPath.hasFirmware);
  assert(std::string(noPath.firmware.path) == "/firmware.bin");
}
