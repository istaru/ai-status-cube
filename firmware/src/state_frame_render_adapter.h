#pragma once

#include "state_frame_consumer.h"

class LvglStateFrameRenderer : public StateFrameRenderer {
 public:
  void renderOverview(const OverviewFrame &frame) override;
  void renderClock(const ClockFrame &frame) override;
  void renderSystem(const SystemFrame &frame) override;
  void renderChat(const ChatFrame &frame) override;
  void renderSaver(TextView time) override;
  void renderOverlay(const OverlayFrame &frame) override;
};

class SerialStateFrameLog : public StateFrameLog {
 public:
  void truncated(const char *field, size_t originalBytes, size_t limitBytes) override;
};

const char *frameRejectReasonName(FrameRejectReason reason);
