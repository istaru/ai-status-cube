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
    assert(click(browsing, 10).page == PG_CLOCK);
    assert(click(browsing, 500).page == PG_OVERVIEW);
    assert(click(browsing, 1000).page == PG_SYSTEM);
    assert(click(browsing, 1500).page == PG_CLOCK);

    assert(update(browsing, 5000, false, PG_SYSTEM).page == PG_CLOCK);
    assert(update(browsing, 16871, false, PG_SYSTEM).page == PG_CLOCK);
    assert(update(browsing, 16872, false, PG_SYSTEM).page == PG_SYSTEM);
  }

  {
    TemporaryBrowsing browsing;
    assert(click(browsing, 10).page == PG_CLOCK);
    assert(update(browsing, 500, true, PG_SYSTEM, BrowseInterrupt::Chat).page == PG_CHAT);
    assert(update(browsing, 600, true, PG_SYSTEM, BrowseInterrupt::Connection).page == PG_WAIT);
    assert(update(browsing, 700, true, PG_SYSTEM).page == PG_CLOCK);
    update(browsing, 731, true, PG_SYSTEM);
    update(browsing, 800, false, PG_SYSTEM);
    update(browsing, 831, false, PG_SYSTEM);
    BrowseOutput afterIgnoredClick = update(browsing, 1132, false, PG_SYSTEM);
    assert(afterIgnoredClick.page == PG_CLOCK);
    assert(afterIgnoredClick.event == ButtonEvent::None);
    assert(update(browsing, 15382, false, PG_SYSTEM).page == PG_SYSTEM);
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
}
