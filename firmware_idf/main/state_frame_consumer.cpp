#include "state_frame_consumer.h"

#include <ArduinoJson.h>
#include <ctype.h>
#include <string.h>

namespace {
constexpr size_t kToolLimit = 4;
constexpr size_t kChatLineLimit = 6;

size_t utf8Prefix(const char *value, size_t length, size_t limit) {
  if (length <= limit) return length;
  size_t end = limit;
  while (end > 0 && (static_cast<unsigned char>(value[end]) & 0xC0) == 0x80) --end;
  return end;
}

bool pageFor(const char *value, PageId &page) {
  if (!value) return false;
  if (!strcmp(value, "overview")) page = PG_OVERVIEW;
  else if (!strcmp(value, "chat")) page = PG_CHAT;
  else if (!strcmp(value, "saver")) page = PG_SAVER;
  else return false;
  return true;
}

int boundedPercent(JsonVariantConst value, int fallback = 0) {
  int number = value.is<int>() ? value.as<int>() : fallback;
  return number < 0 ? 0 : number > 100 ? 100 : number;
}

// date_ascii 形如 "07-16 WED"：只认开头 "MM-DD"，认不出就留 0（调用方跳过）
void parseMonthDay(TextView date, uint8_t &month, uint8_t &day) {
  month = 0;
  day = 0;
  if (date.size < 5) return;
  const char *s = date.data;
  bool digits = isdigit((unsigned char)s[0]) && isdigit((unsigned char)s[1]) &&
                isdigit((unsigned char)s[3]) && isdigit((unsigned char)s[4]);
  if (!digits || s[2] != '-') return;
  uint8_t m = (uint8_t)((s[0] - '0') * 10 + (s[1] - '0'));
  uint8_t d = (uint8_t)((s[3] - '0') * 10 + (s[4] - '0'));
  if (m < 1 || m > 12 || d < 1 || d > 31) return;
  month = m;
  day = d;
}

TextView limitedText(JsonVariantConst value, size_t limit, const char *field,
                     FrameConsumeResult &result, StateFrameLog *log) {
  const char *raw = value.is<const char *>() ? value.as<const char *>() : "";
  size_t original = strlen(raw);
  size_t length = utf8Prefix(raw, original, limit);
  if (length != original) {
    result.truncationCount++;
    if (log) log->truncated(field, original, limit);
  }
  return TextView(raw, length);
}
}  // namespace

FrameConsumeResult StateFrameConsumer::consume(const char *rawFrame) {
  FrameConsumeResult result;
  JsonDocument document;
  DeserializationError error = deserializeJson(document, rawFrame ? rawFrame : "");
  if (error) {
    result.rejectReason = FrameRejectReason::InvalidJson;
    return result;
  }
  if (!document.is<JsonObject>()) {
    result.rejectReason = FrameRejectReason::InvalidRoot;
    return result;
  }
  JsonObjectConst root = document.as<JsonObjectConst>();
  const char *type = root["type"].is<const char *>() ? root["type"].as<const char *>() : nullptr;
  if (!type || strcmp(type, "state")) {
    result.rejectReason = FrameRejectReason::InvalidType;
    return result;
  }
  const char *pageName = root["page"].is<const char *>() ? root["page"].as<const char *>() : nullptr;
  if (!pageFor(pageName, result.automaticPage)) {
    result.rejectReason = FrameRejectReason::UnknownPage;
    return result;
  }

  TextView dateAscii = limitedText(root["date_ascii"], 128, "date_ascii", result, log_);
  TextView time = limitedText(root["time"], 128, "time", result, log_);
  parseMonthDay(dateAscii, result.dateMonth, result.dateDay);

  // 页脚（两页共用一枚）吃的是 date_full / time_full："2026-07-21 周二" +
  // "00:41:23"。date_ascii 另供开机彩蛋解析月日，time 供屏保页小字时间。
  FooterFrame footer;
  footer.date = limitedText(root["date_full"], 128, "date_full", result, log_);
  footer.time = limitedText(root["time_full"], 128, "time_full", result, log_);

  OverviewFrame overview;
  overview.footer = footer;
  JsonArrayConst tools = root["tools"].as<JsonArrayConst>();
  overview.toolCount = tools.size() > kToolLimit ? kToolLimit : tools.size();
  if (tools.size() > kToolLimit) {
    result.truncationCount++;
    if (log_) log_->truncated("tools", tools.size(), kToolLimit);
  }
  for (size_t i = 0; i < overview.toolCount; ++i) {
    JsonObjectConst source = tools[i].as<JsonObjectConst>();
    ToolFrame &target = overview.tools[i];
    target.id = limitedText(source["id"], 48, "tools.id", result, log_);
    target.model = limitedText(source["model"], 96, "tools.model", result, log_);
    target.mood = limitedText(source["mood"], 48, "tools.mood", result, log_);
    const char *status = source["status"] | "idle";
    target.working = !strcmp(status, "working");
    target.contextPercent = boundedPercent(source["context_pct"]);
    target.sessions = source["sessions"].is<int>() ? source["sessions"].as<int>() : 1;
    if (target.sessions < 1) target.sessions = 1;
  }

  WeatherStatusFrame weatherStatus;
  JsonObjectConst weather = root["weather"].as<JsonObjectConst>();
  const char *weatherCity = weather["city"] | "";
  const char *weatherDescription = weather["desc"] | "";
  weatherStatus.available = !weather.isNull() && weather["city"].is<const char *>() &&
      weather["desc"].is<const char *>() && weather["temp"].is<float>() &&
      weather["tmin"].is<float>() && weather["tmax"].is<float>() &&
      weatherCity[0] != '\0' && weatherDescription[0] != '\0';
  if (weatherStatus.available) {
    weatherStatus.weather.city = limitedText(weather["city"], 48, "weather.city", result, log_);
    weatherStatus.weather.description = limitedText(weather["desc"], 48, "weather.desc", result, log_);
    weatherStatus.weather.temperature = weather["temp"] | 0;
    weatherStatus.weather.minimum = weather["tmin"] | 0;
    weatherStatus.weather.maximum = weather["tmax"] | 0;
  }

  SystemStatusFrame system;
  JsonObjectConst systemJson = root["system"].as<JsonObjectConst>();
  // 不再看 system.battery：页眉已经不显示电量了，而台式机根本没有电池，
  // 再把它当必要条件会让整条状态栏在台式机上永远不显示（2026-07-21）。
  system.available = !systemJson.isNull() &&
      systemJson["cpu"].is<float>() && systemJson["mem"].is<float>() &&
      systemJson["down_kbps"].is<float>() && systemJson["up_kbps"].is<float>();
  if (system.available) {
    system.cpuPercent = boundedPercent(systemJson["cpu"]);
    system.memoryPercent = boundedPercent(systemJson["mem"]);
    system.downloadKbps = systemJson["down_kbps"] | 0.0f;
    system.uploadKbps = systemJson["up_kbps"] | 0.0f;
  }

  // daemon 只在有聊天内容时才带 chat 字段（BuildStateFrame：有 chat 才切对话页）。
  // chat 为 null 时不能拿空帧去渲染，否则本地唤醒提示刚画上就会被下一帧清掉。
  JsonObjectConst chatJson = root["chat"].as<JsonObjectConst>();
  const bool hasChat = !chatJson.isNull();
  ChatFrame chat;
  if (hasChat) {
    const char *chatState = chatJson["state"] | "listening";
    if (!strcmp(chatState, "thinking")) chat.state = ChatState::Thinking;
    else if (!strcmp(chatState, "speaking")) chat.state = ChatState::Speaking;
    JsonArrayConst lines = chatJson["lines"].as<JsonArrayConst>();
    chat.lineCount = lines.size() > kChatLineLimit ? kChatLineLimit : lines.size();
    if (lines.size() > kChatLineLimit) {
      result.truncationCount++;
      if (log_) log_->truncated("chat.lines", lines.size(), kChatLineLimit);
    }
    for (size_t i = 0; i < chat.lineCount; ++i) {
      JsonObjectConst source = lines[i].as<JsonObjectConst>();
      const char *role = source["role"] | "assistant";
      chat.lines[i].fromUser = !strcmp(role, "user");
      chat.lines[i].text = limitedText(source["text"], 600, "chat.lines.text", result, log_);
    }
    // 方案 A：从最新一条倒着找 assistant 行，拷给主循环做 TTS 触发比对
    for (size_t i = chat.lineCount; i > 0; --i) {
      const ChatLineFrame &line = chat.lines[i - 1];
      if (line.fromUser) continue;
      const size_t n = line.text.size < sizeof(result.newestAssistantText) - 1
                           ? line.text.size
                           : sizeof(result.newestAssistantText) - 1;
      memcpy(result.newestAssistantText, line.text.data, n);
      result.newestAssistantText[n] = '\0';
      result.newestAssistantTextBytes = n;
      result.hasNewestAssistantText = true;
      break;
    }
  }

  OverlayFrame overlay;
  JsonObjectConst alert = root["alert"].as<JsonObjectConst>();
  overlay.hasAlert = !alert.isNull();
  if (overlay.hasAlert) {
    const char *level = alert["level"] | "";
    overlay.warning = !strcmp(level, "warn");
    overlay.alertText = limitedText(alert["text"], 128, "alert.text", result, log_);
  }
  overlay.brightness = boundedPercent(root["brightness"], 100);

  // OTA：字段缺失或为 null 都表示 daemon 没发布过固件，直接跳过。
  // SHA 长度必须在拷贝之前验：sha256 缓冲正好 64+1，65 位的脏数据拷进去会被
  // 截成看着合法的 64 位，之后 valid() 再也看不出来。宁可不升也不能瞎升。
  JsonObjectConst firmware = root["firmware"].as<JsonObjectConst>();
  const char *firmwareSha = firmware["sha256"] | "";
  if (!firmware.isNull() && strlen(firmwareSha) == 64 &&
      firmware["size"].is<uint32_t>() && firmware["port"].is<uint16_t>()) {
    OtaOffer &offer = result.firmware;
    snprintf(offer.sha256, sizeof(offer.sha256), "%s", firmwareSha);
    snprintf(offer.version, sizeof(offer.version), "%s", firmware["version"] | "");
    snprintf(offer.path, sizeof(offer.path), "%s", firmware["path"] | "/firmware.bin");
    offer.size = firmware["size"] | 0u;
    offer.port = firmware["port"] | 0u;
    // 成不成立由 OtaOffer 自己说了算，与 otaOffer() 那边同一套标准
    result.hasFirmware = offer.valid();
    if (!result.hasFirmware) offer = OtaOffer{};  // 不成立就别留半份数据
  }

  renderer_.renderOverview(overview);
  renderer_.renderWeather(weatherStatus);
  renderer_.renderStatus(system);
  if (hasChat) renderer_.renderChat(chat);
  renderer_.renderSaver(time);
  renderer_.renderOverlay(overlay);

  JsonObjectConst speakerTest = root["speaker_test"].as<JsonObjectConst>();
  const char *speakerTestId = speakerTest["id"] | "";
  if (!speakerTest.isNull() && speakerTestId[0] != '\0' &&
      strlen(speakerTestId) < sizeof(result.speakerTestId)) {
    snprintf(result.speakerTestId, sizeof(result.speakerTestId), "%s", speakerTestId);
    result.hasSpeakerTest = true;
  }
  result.accepted = true;
  return result;
}
