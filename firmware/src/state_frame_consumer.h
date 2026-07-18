#pragma once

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
};

class StateFrameRenderer {
 public:
  virtual ~StateFrameRenderer() = default;
  virtual void renderOverview(const OverviewFrame &frame) = 0;
  virtual void renderClock(const ClockFrame &frame) = 0;
  virtual void renderSystem(const SystemFrame &frame) = 0;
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
