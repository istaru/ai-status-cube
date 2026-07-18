#pragma once

#include <stdint.h>

enum class NavigationAction {
  None,
  ShowClock,
  ShowOverview,
  ShowSystem,
  DoubleClick,
  LongPress,
  ResumeAutomatic,
};

class ButtonNavigation {
 public:
  NavigationAction update(uint32_t nowMs, bool pressed, bool interrupted);

 private:
  bool rawPressed_ = false;
  bool stablePressed_ = false;
  uint32_t rawChangedAt_ = 0;
  uint32_t releasedAt_ = 0;
  uint8_t clickCount_ = 0;
  uint8_t browsePage_ = 0;
  bool browsing_ = false;
  uint32_t lastBrowseAt_ = 0;
  uint32_t pressedAt_ = 0;
  bool longPressFired_ = false;
  bool ignoreUntilRelease_ = false;
};
