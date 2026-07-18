#include "temporary_browsing.h"

namespace {
constexpr uint32_t kDebounceMs = 30;
constexpr uint32_t kMultiClickMs = 300;
constexpr uint32_t kBrowseTimeoutMs = 15000;
constexpr uint32_t kLongPressMs = 1000;
constexpr PageId kPages[] = {PG_CLOCK, PG_OVERVIEW, PG_SYSTEM};
constexpr uint8_t kPageCount = sizeof(kPages) / sizeof(kPages[0]);
}

BrowseOutput TemporaryBrowsing::update(const BrowseInput &input) {
  ButtonEvent event = ButtonEvent::None;
  if (browsing_ && input.nowMs - lastBrowseAt_ >= kBrowseTimeoutMs) {
    browsing_ = false;
    nextPage_ = 0;
  }

  if (input.interrupt != BrowseInterrupt::None) {
    ignoreUntilRelease_ = true;
    rawPressed_ = input.pressed;
    stablePressed_ = input.pressed;
    clickCount_ = 0;
    PageId page = input.interrupt == BrowseInterrupt::Connection ? PG_WAIT : PG_CHAT;
    return {page, ButtonEvent::None};
  }

  if (ignoreUntilRelease_) {
    if (input.pressed) {
      return {browsing_ ? temporaryPage_ : input.automaticPage, ButtonEvent::None};
    }
    ignoreUntilRelease_ = false;
    rawPressed_ = false;
    stablePressed_ = false;
    rawChangedAt_ = input.nowMs;
    longPressFired_ = false;
  }

  if (input.pressed != rawPressed_) {
    rawPressed_ = input.pressed;
    rawChangedAt_ = input.nowMs;
  }

  if (stablePressed_ != rawPressed_ &&
      input.nowMs - rawChangedAt_ >= kDebounceMs) {
    stablePressed_ = rawPressed_;
    if (stablePressed_) {
      pressedAt_ = input.nowMs;
      longPressFired_ = false;
    } else if (!longPressFired_) {
      clickCount_++;
      releasedAt_ = input.nowMs;
      if (clickCount_ == 2) {
        clickCount_ = 0;
        event = ButtonEvent::MuteRequested;
      }
    }
  }

  if (stablePressed_ && !longPressFired_ &&
      input.nowMs - pressedAt_ >= kLongPressMs) {
    longPressFired_ = true;
    clickCount_ = 0;
    event = ButtonEvent::ReconfigureRequested;
  }

  if (clickCount_ == 1 && input.nowMs - releasedAt_ > kMultiClickMs) {
    clickCount_ = 0;
    temporaryPage_ = kPages[nextPage_];
    nextPage_ = (nextPage_ + 1) % kPageCount;
    browsing_ = true;
    lastBrowseAt_ = input.nowMs;
  }

  return {browsing_ ? temporaryPage_ : input.automaticPage, event};
}
