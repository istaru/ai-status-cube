#include "button_navigation.h"

namespace {
constexpr uint32_t kDebounceMs = 30;
constexpr uint32_t kMultiClickMs = 300;
constexpr uint32_t kBrowseTimeoutMs = 15000;
constexpr uint32_t kLongPressMs = 1000;
}

NavigationAction ButtonNavigation::update(uint32_t nowMs, bool pressed, bool interrupted) {
  if (interrupted) {
    ignoreUntilRelease_ = true;
    rawPressed_ = pressed;
    stablePressed_ = pressed;
    clickCount_ = 0;
    return NavigationAction::None;
  }

  if (ignoreUntilRelease_) {
    if (pressed) return NavigationAction::None;
    ignoreUntilRelease_ = false;
    rawPressed_ = false;
    stablePressed_ = false;
    rawChangedAt_ = nowMs;
    longPressFired_ = false;
  }

  if (pressed != rawPressed_) {
    rawPressed_ = pressed;
    rawChangedAt_ = nowMs;
  }

  if (stablePressed_ != rawPressed_ && nowMs - rawChangedAt_ >= kDebounceMs) {
    stablePressed_ = rawPressed_;
    if (stablePressed_) {
      pressedAt_ = nowMs;
      longPressFired_ = false;
    } else if (!longPressFired_) {
      clickCount_++;
      releasedAt_ = nowMs;
      if (clickCount_ == 2) {
        clickCount_ = 0;
        return NavigationAction::DoubleClick;
      }
    }
  }

  if (stablePressed_ && !longPressFired_ && nowMs - pressedAt_ >= kLongPressMs) {
    longPressFired_ = true;
    clickCount_ = 0;
    return NavigationAction::LongPress;
  }

  if (clickCount_ == 1 && nowMs - releasedAt_ > kMultiClickMs) {
    clickCount_ = 0;
    static const NavigationAction pages[] = {
        NavigationAction::ShowClock,
        NavigationAction::ShowOverview,
        NavigationAction::ShowSystem,
    };
    constexpr uint8_t pageCount = sizeof(pages) / sizeof(pages[0]);
    NavigationAction action = pages[browsePage_];
    browsePage_ = (browsePage_ + 1) % pageCount;
    browsing_ = true;
    lastBrowseAt_ = nowMs;
    return action;
  }
  if (browsing_ && nowMs - lastBrowseAt_ >= kBrowseTimeoutMs) {
    browsing_ = false;
    browsePage_ = 0;
    return NavigationAction::ResumeAutomatic;
  }
  return NavigationAction::None;
}
