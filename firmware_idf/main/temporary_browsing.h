#pragma once

#include <stdint.h>

#include "pages/page_id.h"

enum class BrowseInterrupt {
  None,
  Chat,
  Connection,
};

enum class ButtonEvent {
  None,
  MuteRequested,
  ReconfigureRequested,
};

struct BrowseInput {
  uint32_t nowMs;
  bool pressed;
  PageId automaticPage;
  BrowseInterrupt interrupt;
  bool speakerTestPlaying = false;
};

struct BrowseOutput {
  PageId page;
  ButtonEvent event;
};

class TemporaryBrowsing {
 public:
  BrowseOutput update(const BrowseInput &input);

  // 唤醒词命中后摁住对话页：窗口期内 update() 恒回 PG_CHAT、忽略按键。
  // 选页逻辑因此收在本状态机里，main.cpp 只负责投递事件。
  void holdChat(uint32_t nowMs);

 private:
  bool rawPressed_ = false;
  bool stablePressed_ = false;
  uint32_t rawChangedAt_ = 0;
  uint32_t releasedAt_ = 0;
  uint32_t pressedAt_ = 0;
  uint32_t lastBrowseAt_ = 0;
  uint8_t clickCount_ = 0;
  uint8_t nextPage_ = 0;
  PageId temporaryPage_ = PG_SAVER;
  bool browsing_ = false;
  bool longPressFired_ = false;
  bool ignoreUntilRelease_ = false;
  uint32_t chatHoldUntilMs_ = 0;
};
