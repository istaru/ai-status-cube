#include <assert.h>

#include "button_navigation.h"

static NavigationAction click(ButtonNavigation &navigation, uint32_t startMs) {
  navigation.update(startMs, true, false);
  navigation.update(startMs + 31, true, false);
  navigation.update(startMs + 40, false, false);
  navigation.update(startMs + 71, false, false);
  return navigation.update(startMs + 372, false, false);
}

int main() {
  {
    ButtonNavigation navigation;

    assert(navigation.update(0, false, false) == NavigationAction::None);
    assert(navigation.update(10, true, false) == NavigationAction::None);
    assert(navigation.update(50, true, false) == NavigationAction::None);
    assert(navigation.update(60, false, false) == NavigationAction::None);
    assert(navigation.update(100, false, false) == NavigationAction::None);
    assert(navigation.update(401, false, false) == NavigationAction::ShowClock);
  }

  {
    ButtonNavigation navigation;
    assert(click(navigation, 10) == NavigationAction::ShowClock);
    assert(click(navigation, 500) == NavigationAction::ShowOverview);
    assert(click(navigation, 1000) == NavigationAction::ShowSystem);
    assert(click(navigation, 1500) == NavigationAction::ShowClock);
  }

  {
    ButtonNavigation navigation;
    assert(click(navigation, 10) == NavigationAction::ShowClock);
    assert(navigation.update(15381, false, false) == NavigationAction::None);
    assert(navigation.update(15382, false, false) == NavigationAction::ResumeAutomatic);
    assert(navigation.update(15383, false, false) == NavigationAction::None);
  }

  {
    ButtonNavigation navigation;
    navigation.update(10, true, false);
    navigation.update(41, true, false);
    navigation.update(50, false, false);
    navigation.update(81, false, false);
    navigation.update(150, true, false);
    navigation.update(181, true, false);
    navigation.update(200, false, false);
    assert(navigation.update(231, false, false) == NavigationAction::DoubleClick);
    assert(navigation.update(600, false, false) == NavigationAction::None);
  }

  {
    ButtonNavigation navigation;
    navigation.update(10, true, false);
    navigation.update(41, true, false);
    assert(navigation.update(1040, true, false) == NavigationAction::None);
    assert(navigation.update(1041, true, false) == NavigationAction::LongPress);
    assert(navigation.update(1100, false, false) == NavigationAction::None);
    assert(navigation.update(1131, false, false) == NavigationAction::None);
    assert(navigation.update(1500, false, false) == NavigationAction::None);
  }

  {
    ButtonNavigation navigation;
    assert(click(navigation, 10) == NavigationAction::ShowClock);
    assert(navigation.update(500, false, true) == NavigationAction::None);
    assert(navigation.update(600, true, true) == NavigationAction::None);
    assert(navigation.update(700, true, false) == NavigationAction::None);
    assert(navigation.update(731, true, false) == NavigationAction::None);
    assert(navigation.update(800, false, false) == NavigationAction::None);
    assert(navigation.update(831, false, false) == NavigationAction::None);
    assert(navigation.update(1132, false, false) == NavigationAction::None);
    assert(navigation.update(15382, false, false) == NavigationAction::ResumeAutomatic);
  }
}
