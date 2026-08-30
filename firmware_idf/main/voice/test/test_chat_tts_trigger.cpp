// 主机端单元测试：方案 A 的 chat.lines 触发判定（指纹去重 + 可播性）。
// 纯 C++（main() + assert，不依赖 Arduino/ESP），本地编译运行：
//   c++ -std=c++17 -I firmware_idf/main \
//       -o /tmp/test_chat_tts_trigger \
//       firmware_idf/main/voice/test/test_chat_tts_trigger.cpp \
//       firmware_idf/main/voice/chat_tts_trigger.cpp && /tmp/test_chat_tts_trigger

#include <assert.h>
#include <string.h>

#include <string>

#include "voice/chat_tts_trigger.h"

static bool feed(ChatTtsTrigger &trigger, const std::string &text) {
  return trigger.update(text.c_str(), text.size());
}

// 第一条可播文本触发；逐字节相同的第二条不重播。
static void testNewTextTriggersOnceAndDedupes() {
  ChatTtsTrigger trigger;
  assert(feed(trigger, "今天天气不错"));
  assert(!feed(trigger, "今天天气不错"));
  assert(feed(trigger, "明天有雨"));
  assert(!feed(trigger, "明天有雨"));
}

// 首尾空白只做 trim，不构成新内容。
static void testTrimBeforeFingerprint() {
  ChatTtsTrigger trigger;
  assert(feed(trigger, "  你好佑伊  "));
  assert(!feed(trigger, "你好佑伊"));
  assert(!feed(trigger, "\t\r\n你好佑伊 \n"));
}

// 空输入与纯空白不触发。
static void testEmptyAndBlankRejected() {
  ChatTtsTrigger trigger;
  assert(!trigger.update(NULL, 0));
  assert(!trigger.update("任意", 0));
  assert(!feed(trigger, ""));
  assert(!feed(trigger, "   \t\n"));
}

// 纯标点（CJK 与 ASCII）都不值得合成播放。
static void testPunctuationOnlyRejected() {
  ChatTtsTrigger trigger;
  assert(!feed(trigger, "。。。"));       // U+3002 CJK 句号
  assert(!feed(trigger, "！？…—"));      // CJK 符号和标点区
  assert(!feed(trigger, "，、；："));      // 全角标点区
  assert(!feed(trigger, "...!?;"));        // ASCII 标点
  assert(!feed(trigger, "“”‘’"));        // U+2018~U+201D 通用标点
  assert(!feed(trigger, " 。 ， ！ "));    // 空白 + 标点混合
}

// 不可播的文本不更新指纹：随后同样内容的可播文本仍应触发。
static void testRejectedTextDoesNotUpdateFingerprint() {
  ChatTtsTrigger trigger;
  assert(feed(trigger, "收到"));
  assert(!feed(trigger, "。。。"));
  assert(!feed(trigger, "收到"));  // 指纹仍是「收到」
  assert(feed(trigger, "收到，马上办"));
}

// 标点包围的正文可播；ASCII 字母数字可播。
static void testSpeakableForms() {
  ChatTtsTrigger trigger;
  assert(feed(trigger, "。好的。"));
  assert(feed(trigger, "OK"));
  assert(feed(trigger, "42"));
  assert(feed(trigger, "a"));
}

// 非法 UTF-8 序列宁播不漏。
static void testInvalidUtf8IsSpeakable() {
  ChatTtsTrigger trigger;
  const char broken[] = {'\xE4', '\xBD', '\0'};  // 3 字节序列被截断
  assert(trigger.update(broken, 2));
}

// reset 清空指纹，同一条文本可以再次触发。
static void testResetClearsFingerprint() {
  ChatTtsTrigger trigger;
  assert(feed(trigger, "重复一次"));
  assert(!feed(trigger, "重复一次"));
  trigger.reset();
  assert(feed(trigger, "重复一次"));
}

// 超长文本按缓冲上限（639 字节）截断比对：前 639 字节相同即判重复。
// 这是当前契约，记录在案——上游 daemon 已把回答截到 200 字（≈600 字节）。
static void testLongTextComparedByPrefix() {
  ChatTtsTrigger trigger;
  const std::string head(639, 'x');
  assert(feed(trigger, head + "AAAA"));
  assert(!feed(trigger, head + "BBBB"));  // 前缀相同 → 视为同一条
  assert(feed(trigger, std::string(638, 'x') + "Z"));
}

int main() {
  testNewTextTriggersOnceAndDedupes();
  testTrimBeforeFingerprint();
  testEmptyAndBlankRejected();
  testPunctuationOnlyRejected();
  testRejectedTextDoesNotUpdateFingerprint();
  testSpeakableForms();
  testInvalidUtf8IsSpeakable();
  testResetClearsFingerprint();
  testLongTextComparedByPrefix();
  return 0;
}
