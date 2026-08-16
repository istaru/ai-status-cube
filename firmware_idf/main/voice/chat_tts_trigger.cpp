#include "chat_tts_trigger.h"

#include <stdint.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_log.h"
#endif

static const char *TAG = "chat_tts_trigger";

#ifdef ESP_PLATFORM
#define TTS_TRIGGER_LOGI(message) ESP_LOGI(TAG, "%s", message)
#else
#define TTS_TRIGGER_LOGI(message) ((void)TAG)
#endif

ChatTtsTrigger::ChatTtsTrigger() : lastBytes_(0), hasLast_(false) {
  lastAssistant_[0] = '\0';
}

bool ChatTtsTrigger::isAsciiSpace(unsigned char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
         c == '\v';
}

namespace {
// UTF-8 解码一个码点，index 前进；非法序列返回 0xFFFD 并前进 1 字节。
uint32_t decodeUtf8(const char *text, size_t bytes, size_t &index) {
  const unsigned char c0 = static_cast<unsigned char>(text[index]);
  if (c0 < 0x80) {
    ++index;
    return c0;
  }
  if ((c0 & 0xE0) == 0xC0 && index + 1 < bytes) {
    const uint32_t cp = ((c0 & 0x1Fu) << 6) |
                        (static_cast<unsigned char>(text[index + 1]) & 0x3Fu);
    index += 2;
    return cp;
  }
  if ((c0 & 0xF0) == 0xE0 && index + 2 < bytes) {
    const uint32_t cp = ((c0 & 0x0Fu) << 12) |
                        ((static_cast<unsigned char>(text[index + 1]) & 0x3Fu) << 6) |
                        (static_cast<unsigned char>(text[index + 2]) & 0x3Fu);
    index += 3;
    return cp;
  }
  if ((c0 & 0xF8) == 0xF0 && index + 3 < bytes) {
    const uint32_t cp = ((c0 & 0x07u) << 18) |
                        ((static_cast<unsigned char>(text[index + 1]) & 0x3Fu) << 12) |
                        ((static_cast<unsigned char>(text[index + 2]) & 0x3Fu) << 6) |
                        (static_cast<unsigned char>(text[index + 3]) & 0x3Fu);
    index += 4;
    return cp;
  }
  ++index;
  return 0xFFFDu;
}

bool isCjkPunctuation(uint32_t cp) {
  return (cp >= 0x3000 && cp <= 0x303F) ||  // CJK 符号和标点（、。！？…—）
         (cp >= 0xFF00 && cp <= 0xFF0F) ||
         (cp >= 0xFF1A && cp <= 0xFF20) ||
         (cp >= 0xFF3B && cp <= 0xFF40) ||
         (cp >= 0xFF5B && cp <= 0xFF65) ||
         (cp >= 0x2000 && cp <= 0x206F);  // 通用标点
}
}  // namespace

bool ChatTtsTrigger::textIsSpeakable(const char *text, size_t bytes) {
  size_t index = 0;
  while (index < bytes) {
    const uint32_t cp = decodeUtf8(text, bytes, index);
    if (cp == 0xFFFD) return true;  // 非法 UTF-8：宁播不漏
    if (cp < 0x80) {
      if (isAsciiSpace(static_cast<unsigned char>(cp))) continue;
      if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
          (cp >= '0' && cp <= '9')) {
        return true;  // ASCII 字母数字
      }
      continue;  // ASCII 标点
    }
    if (!isCjkPunctuation(cp)) return true;  // 非标点文字（中文等）
  }
  return false;  // 仅剩空白与标点
}

bool ChatTtsTrigger::update(const char *text, size_t bytes) {
  if (text == NULL || bytes == 0) {
    return false;
  }
  size_t start = 0;
  size_t end = bytes;
  while (start < end && isAsciiSpace((unsigned char)text[start])) {
    ++start;
  }
  while (end > start && isAsciiSpace((unsigned char)text[end - 1])) {
    --end;
  }
  if (end == start || !textIsSpeakable(text + start, end - start)) {
    return false;  // trim 后空/全标点：不可播，且不更新指纹
  }
  const char *trimmed = text + start;
  const size_t trimmed_len = end - start;
  const size_t compare_len =
      trimmed_len < sizeof(lastAssistant_) - 1 ? trimmed_len
                                               : sizeof(lastAssistant_) - 1;
  if (hasLast_ && lastBytes_ == compare_len &&
      memcmp(lastAssistant_, trimmed, compare_len) == 0) {
    return false;  // 与上一条逐字节相等：不重播
  }
  memcpy(lastAssistant_, trimmed, compare_len);
  lastAssistant_[compare_len] = '\0';
  lastBytes_ = compare_len;
  hasLast_ = true;
  TTS_TRIGGER_LOGI("触发检测完成：检测到新的可播回答");
  return true;
}

void ChatTtsTrigger::reset() {
  lastBytes_ = 0;
  hasLast_ = false;
  lastAssistant_[0] = '\0';
}
