#pragma once

#include <stdint.h>

#include "state_frame_types.h"

enum class FrameRejectReason {
  None,
  InvalidJson,
  InvalidRoot,
  InvalidType,
  UnknownPage,
};

struct FrameConsumeResult {
  bool accepted = false;
  PageId automaticPage = PG_OVERVIEW;
  FrameRejectReason rejectReason = FrameRejectReason::None;
  size_t truncationCount = 0;
  // 从 date_ascii（"07-16 WED"）解析出的月/日，解析不出为 0。
  // 供开机彩蛋判断日期用——TextView 出了 consume() 就失效，所以这里存整数。
  uint8_t dateMonth = 0;
  uint8_t dateDay = 0;
  // OTA（ADR-0005）：daemon 已发布固件的信息。这里整份拷贝而不是留 TextView，
  // 理由同上面的月/日——下载要在 consume() 返回之后才发起，那时视图早失效了。
  bool hasFirmware = false;
  char firmwareSha[65] = {};
  char firmwareVersion[33] = {};
  char firmwarePath[40] = {};
  uint32_t firmwareSize = 0;
  uint16_t firmwarePort = 0;
};

class StateFrameRenderer {
 public:
  virtual ~StateFrameRenderer() = default;
  virtual void renderOverview(const OverviewFrame &frame) = 0;
  virtual void renderWeather(const WeatherStatusFrame &frame) = 0;
  virtual void renderStatus(const SystemStatusFrame &frame) = 0;
  virtual void renderChat(const ChatFrame &frame) = 0;
  virtual void renderSaver(TextView time) = 0;
  virtual void renderOverlay(const OverlayFrame &frame) = 0;
};

class StateFrameLog {
 public:
  virtual ~StateFrameLog() = default;
  virtual void truncated(const char *field, size_t originalBytes, size_t limitBytes) = 0;
};

class StateFrameConsumer {
 public:
  explicit StateFrameConsumer(StateFrameRenderer &renderer, StateFrameLog *log = nullptr)
      : renderer_(renderer), log_(log) {}

  FrameConsumeResult consume(const char *rawFrame);

 private:
  StateFrameRenderer &renderer_;
  StateFrameLog *log_;
};
