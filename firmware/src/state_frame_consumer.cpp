#include "state_frame_consumer.h"

#include <ArduinoJson.h>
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
  else if (!strcmp(value, "clock")) page = PG_CLOCK;
  else if (!strcmp(value, "system")) page = PG_SYSTEM;
  else if (!strcmp(value, "chat")) page = PG_CHAT;
  else if (!strcmp(value, "saver")) page = PG_SAVER;
  else return false;
  return true;
}

int boundedPercent(JsonVariantConst value, int fallback = 0) {
  int number = value.is<int>() ? value.as<int>() : fallback;
  return number < 0 ? 0 : number > 100 ? 100 : number;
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

  TextView dateChinese = limitedText(root["date"], 128, "date", result, log_);
  TextView dateAscii = limitedText(root["date_ascii"], 128, "date_ascii", result, log_);
  TextView time = limitedText(root["time"], 128, "time", result, log_);

  OverviewFrame overview;
  overview.footerDate = dateAscii;
  overview.footerTime = time;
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

  ClockFrame clock;
  clock.dateChinese = dateChinese;
  clock.dateAscii = dateAscii;
  clock.time = time;
  JsonObjectConst weather = root["weather"].as<JsonObjectConst>();
  clock.hasWeather = !weather.isNull();
  if (clock.hasWeather) {
    clock.weather.city = limitedText(weather["city"], 48, "weather.city", result, log_);
    clock.weather.description = limitedText(weather["desc"], 48, "weather.desc", result, log_);
    clock.weather.temperature = weather["temp"] | 0;
    clock.weather.minimum = weather["tmin"] | 0;
    clock.weather.maximum = weather["tmax"] | 0;
  }

  SystemFrame system;
  JsonObjectConst systemJson = root["system"].as<JsonObjectConst>();
  system.available = !systemJson.isNull();
  system.footerDate = dateAscii;
  system.footerTime = time;
  if (system.available) {
    system.cpuPercent = boundedPercent(systemJson["cpu"]);
    system.memoryPercent = boundedPercent(systemJson["mem"]);
    system.downloadKbps = systemJson["down_kbps"] | 0.0f;
    system.uploadKbps = systemJson["up_kbps"] | 0.0f;
    system.batteryPercent = boundedPercent(systemJson["battery"]["pct"]);
  }

  ChatFrame chat;
  chat.footerDate = dateAscii;
  chat.footerTime = time;
  JsonObjectConst chatJson = root["chat"].as<JsonObjectConst>();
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

  OverlayFrame overlay;
  JsonObjectConst alert = root["alert"].as<JsonObjectConst>();
  overlay.hasAlert = !alert.isNull();
  if (overlay.hasAlert) {
    const char *level = alert["level"] | "";
    overlay.warning = !strcmp(level, "warn");
    overlay.alertText = limitedText(alert["text"], 128, "alert.text", result, log_);
  }
  overlay.brightness = boundedPercent(root["brightness"], 100);

  renderer_.renderOverview(overview);
  renderer_.renderClock(clock);
  renderer_.renderSystem(system);
  renderer_.renderChat(chat);
  renderer_.renderSaver(time);
  renderer_.renderOverlay(overlay);
  result.accepted = true;
  return result;
}
