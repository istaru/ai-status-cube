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
  void renderClock(const ClockFrame &value) override {
    hasWeather = value.hasWeather;
    if (hasWeather) weatherCity = text(value.weather.city);
    clockCalls++;
  }
  void renderSystem(const SystemFrame &value) override {
    systemAvailable = value.available;
    systemCpu = value.cpuPercent;
    systemCalls++;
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
  bool firstToolWorking = false, hasWeather = false, systemAvailable = false;
  bool hasAlert = false, warning = false;
  int firstToolContext = 0, systemCpu = 0, brightness = 0;
  std::string saverTime;
  int overviewCalls = 0, clockCalls = 0, systemCalls = 0;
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

  FrameConsumeResult minimal = consumer.consume(R"({"type":"state","page":"clock","extra":"ignored"})");
  assert(minimal.accepted);
  assert(minimal.automaticPage == PG_CLOCK);
  assert(minimal.truncationCount == 0);
  assert(renderer.overviewCalls == 1);
  assert(renderer.clockCalls == 1);
  assert(renderer.systemCalls == 1);
  assert(renderer.chatCalls == 1);
  assert(renderer.saverCalls == 1);
  assert(renderer.overlayCalls == 1);
  assert(renderer.toolCount == 0);
  assert(!renderer.hasWeather);
  assert(!renderer.systemAvailable);
  assert(renderer.chatLineCount == 0);
  assert(renderer.brightness == 100);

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
  assert(renderer.systemAvailable && renderer.systemCpu == 42);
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
}
