#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

enum PageId : int {
  PG_WAIT = -1,
  PG_UNINIT = -2,
  PG_OVERVIEW = 0,
  PG_CLOCK,
  PG_SYSTEM,
  PG_CHAT,
  PG_SAVER,
  PG_COUNT,
};

extern int curPage;
void buildUi(lv_obj_t *scr);
void applyFrame(JsonDocument &frame);
void waitingUpdate(const char *reason, const char *info);
void showPage(int which);
void showTemporaryPage(PageId page);
void resumeAutomaticPage();
bool automaticPageIsChat();
void backlightInit();
void backlightSet(int pct);
