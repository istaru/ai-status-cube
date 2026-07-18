#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

#include "page_id.h"

extern PageId curPage;
void buildUi(lv_obj_t *scr);
PageId applyFrame(JsonDocument &frame);
void waitingUpdate(const char *reason, const char *info);
void showPage(PageId which);
void backlightInit();
void backlightSet(int pct);
