#pragma once

#include <stddef.h>

#include "pages/page_id.h"

struct TextView {
  // 视图只在 StateFrameRenderer 的当前同步回调内有效，adapter 不得保存 data。
  TextView() : data(""), size(0) {}
  TextView(const char *dataValue, size_t sizeValue) : data(dataValue), size(sizeValue) {}

  const char *data;
  size_t size;
};

struct ToolFrame {
  TextView id;
  TextView model;
  TextView mood;
  bool working = false;
  int contextPercent = 0;
  int sessions = 1;
};

// 页脚：总览 / 对话两页共用同一枚，渲染在 components/footer.cpp。
// date 来自 date_full（"2026-07-21 周二"），time 来自 time_full（"00:41:23"）。
struct FooterFrame {
  TextView date;
  TextView time;
};

struct OverviewFrame {
  ToolFrame tools[4];
  size_t toolCount = 0;
  FooterFrame footer;
};

struct WeatherFrame {
  TextView city;
  TextView description;
  int temperature = 0;
  int minimum = 0;
  int maximum = 0;
};

struct WeatherStatusFrame {
  bool available = false;
  WeatherFrame weather;
};

// 全局右上角状态栏：所有页面共用，不属于某个独立页面。
struct SystemStatusFrame {
  bool available = false;
  int cpuPercent = 0;
  int memoryPercent = 0;
  float downloadKbps = 0;
  float uploadKbps = 0;
};

struct ChatLineFrame {
  bool fromUser = false;
  TextView text;
};

enum class ChatState { Listening, Thinking, Speaking };

struct ChatFrame {
  ChatState state = ChatState::Listening;
  ChatLineFrame lines[6];
  size_t lineCount = 0;
};

struct OverlayFrame {
  bool hasAlert = false;
  bool warning = false;
  TextView alertText;
  int brightness = 100;
};
