#pragma once

#include <stddef.h>

// 方案 A 触发模块：比对状态帧最新 assistant 行，发现"新的、可播的回答"即返回 true。
// 纯 C++，无 Arduino/ESP 依赖（ESP_PLATFORM 守卫仅在目标固件启用日志），可主机测试。
class ChatTtsTrigger {
 public:
  ChatTtsTrigger();
  // 返回 true 表示这是一条"新的、值得合成播放"的 assistant 文本；
  // 空文本、trim 后空/全标点、与上一条指纹相同的文本均返回 false（且不更新指纹）。
  bool update(const char *text, size_t bytes);
  void reset();

 private:
  static bool isAsciiSpace(unsigned char c);
  static bool textIsSpeakable(const char *text, size_t bytes);

  char lastAssistant_[640];
  size_t lastBytes_;
  bool hasLast_;
};
