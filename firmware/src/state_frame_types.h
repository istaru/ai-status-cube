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

struct OverviewFrame {
  ToolFrame tools[4];
  size_t toolCount = 0;
  TextView footerDate;
  TextView footerTime;
};

struct WeatherFrame {
  TextView city;
  TextView description;
  int temperature = 0;
  int minimum = 0;
  int maximum = 0;
};

struct ClockFrame {
  TextView dateChinese;
  TextView dateAscii;
  TextView time;
  bool hasWeather = false;
  WeatherFrame weather;
};

struct SystemFrame {
  bool available = false;
  int cpuPercent = 0;
  int memoryPercent = 0;
  float downloadKbps = 0;
  float uploadKbps = 0;
  int batteryPercent = 0;
  TextView footerDate;
  TextView footerTime;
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
  TextView footerDate;
  TextView footerTime;
};

struct OverlayFrame {
  bool hasAlert = false;
  bool warning = false;
  TextView alertText;
  int brightness = 100;
};
