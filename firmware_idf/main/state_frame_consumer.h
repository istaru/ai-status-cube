#pragma once

#include <stdint.h>

#include "ota_offer.h"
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
  // OTA（ADR-0005）：daemon 已发布固件的信息。hasFirmware 为真时 firmware 可以
  // 原样交给 otaOffer()，调用方不必再拆装一遍。自带存储的理由见 ota_offer.h。
  bool hasFirmware = false;
  OtaOffer firmware;
  bool hasSpeakerTest = false;
  char speakerTestId[48] = {};
  // 方案 A：最新一条 assistant 回答文本（供主循环判定是否触发端侧 TTS 合成）。
  // TextView 只在 consume() 同步回调内有效，这里当场拷贝走。
  bool hasNewestAssistantText = false;
  char newestAssistantText[640] = {};
  size_t newestAssistantTextBytes = 0;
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
