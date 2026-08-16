#include "temporary_browsing.h"

namespace {
constexpr uint32_t kDebounceMs = 30;
constexpr uint32_t kMultiClickMs = 300;
constexpr uint32_t kBrowseTimeoutMs = 15000;
constexpr uint32_t kLongPressMs = 1000;
// 语音对话窗口预算：提示音约 2 秒 + 录音最长 8 秒 + 上行与 daemon 应答余量。
constexpr uint32_t kChatHoldMs = 15000;
constexpr PageId kPages[] = {PG_SAVER, PG_OVERVIEW};
constexpr uint8_t kPageCount = sizeof(kPages) / sizeof(kPages[0]);
}

void TemporaryBrowsing::holdChat(uint32_t nowMs) {
  chatHoldUntilMs_ = nowMs + kChatHoldMs;
}

BrowseOutput TemporaryBrowsing::update(const BrowseInput &input) {
  ButtonEvent event = ButtonEvent::None;
  if (browsing_ && input.nowMs - lastBrowseAt_ >= kBrowseTimeoutMs) {
    browsing_ = false;
    nextPage_ = 0;
  }

  if (input.interrupt != BrowseInterrupt::None && !input.speakerTestPlaying) {
    ignoreUntilRelease_ = true;
    rawPressed_ = input.pressed;
    stablePressed_ = input.pressed;
    clickCount_ = 0;
    PageId page = input.interrupt == BrowseInterrupt::Connection ? PG_WAIT : PG_CHAT;
    return {page, ButtonEvent::None};
  }

  if (input.speakerTestPlaying) {
    chatHoldUntilMs_ = 0;
    ignoreUntilRelease_ = false;
  }

  // 语音对话窗口：与 Chat 中断同等待遇——摁住对话页、忽略按键；
  // 但排在 Connection 中断之后，失联时等待页照样顶上来。
  // 用减法比较而非 nowMs < until，millis() 回绕时窗口判定仍然正确。
  if (static_cast<int32_t>(chatHoldUntilMs_ - input.nowMs) > 0) {
    ignoreUntilRelease_ = true;
    rawPressed_ = input.pressed;
    stablePressed_ = input.pressed;
    clickCount_ = 0;
    return {PG_CHAT, ButtonEvent::None};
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

  PageId page = input.speakerTestPlaying ? PG_CHAT
                                         : (browsing_ ? temporaryPage_ : input.automaticPage);
  return {page, event};
}
