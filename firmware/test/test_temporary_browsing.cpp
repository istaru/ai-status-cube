#include <assert.h>

#include "temporary_browsing.h"

static BrowseOutput update(TemporaryBrowsing &browsing, uint32_t nowMs,
                           bool pressed, PageId automaticPage = PG_OVERVIEW,
                           BrowseInterrupt interrupt = BrowseInterrupt::None) {
  return browsing.update({nowMs, pressed, automaticPage, interrupt});
}

static BrowseOutput click(TemporaryBrowsing &browsing, uint32_t startMs,
                          PageId automaticPage = PG_OVERVIEW) {
  update(browsing, startMs, true, automaticPage);
  update(browsing, startMs + 31, true, automaticPage);
  update(browsing, startMs + 40, false, automaticPage);
  update(browsing, startMs + 71, false, automaticPage);
  return update(browsing, startMs + 372, false, automaticPage);
}

int main() {
  {
    TemporaryBrowsing browsing;
    assert(update(browsing, 0, false).page == PG_OVERVIEW);
    assert(click(browsing, 10).page == PG_SAVER);
    assert(click(browsing, 500).page == PG_OVERVIEW);
    assert(click(browsing, 1000).page == PG_SAVER);

    assert(update(browsing, 5000, false, PG_OVERVIEW).page == PG_SAVER);
    assert(update(browsing, 16371, false, PG_OVERVIEW).page == PG_SAVER);
    assert(update(browsing, 16372, false, PG_OVERVIEW).page == PG_OVERVIEW);
  }

  {
    TemporaryBrowsing browsing;
    assert(click(browsing, 10).page == PG_SAVER);
    assert(update(browsing, 500, true, PG_OVERVIEW, BrowseInterrupt::Chat).page == PG_CHAT);
    assert(update(browsing, 600, true, PG_OVERVIEW, BrowseInterrupt::Connection).page == PG_WAIT);
    assert(update(browsing, 700, true, PG_OVERVIEW).page == PG_SAVER);
    update(browsing, 731, true, PG_OVERVIEW);
    update(browsing, 800, false, PG_OVERVIEW);
    update(browsing, 831, false, PG_OVERVIEW);
    BrowseOutput afterIgnoredClick = update(browsing, 1132, false, PG_OVERVIEW);
    assert(afterIgnoredClick.page == PG_SAVER);
    assert(afterIgnoredClick.event == ButtonEvent::None);
    assert(update(browsing, 15382, false, PG_OVERVIEW).page == PG_OVERVIEW);
  }

  {
    TemporaryBrowsing browsing;
    update(browsing, 10, true);
    update(browsing, 41, true);
    update(browsing, 50, false);
    update(browsing, 81, false);
    update(browsing, 150, true);
    update(browsing, 181, true);
    update(browsing, 200, false);
    BrowseOutput doubleClick = update(browsing, 231, false);
    assert(doubleClick.page == PG_OVERVIEW);
    assert(doubleClick.event == ButtonEvent::MuteRequested);

    TemporaryBrowsing longPressBrowsing;
    update(longPressBrowsing, 10, true);
    update(longPressBrowsing, 41, true);
    assert(update(longPressBrowsing, 1040, true).event == ButtonEvent::None);
    BrowseOutput longPress = update(longPressBrowsing, 1041, true);
    assert(longPress.page == PG_OVERVIEW);
    assert(longPress.event == ButtonEvent::ReconfigureRequested);
  }

  {
    // 唤醒后的语音对话窗口：摁住 PG_CHAT，忽略按键，15 秒到期落回自动页
    TemporaryBrowsing browsing;
    browsing.holdChat(1000);
    assert(update(browsing, 1000, false, PG_OVERVIEW).page == PG_CHAT);
    assert(update(browsing, 15999, false, PG_OVERVIEW).page == PG_CHAT);
    assert(update(browsing, 16000, false, PG_OVERVIEW).page == PG_OVERVIEW);
  }

  {
    // 窗口期内的点击被忽略，不会切页也不会产生事件
    TemporaryBrowsing browsing;
    browsing.holdChat(1000);
    BrowseOutput duringHold = click(browsing, 2000, PG_OVERVIEW);
    assert(duringHold.page == PG_CHAT);
    assert(duringHold.event == ButtonEvent::None);
  }

  {
    // 失联中断优先于语音窗口：daemon 掉线时等待页照样顶上来
    TemporaryBrowsing browsing;
    browsing.holdChat(1000);
    assert(update(browsing, 2000, false, PG_OVERVIEW,
                  BrowseInterrupt::Connection).page == PG_WAIT);
  }
}
