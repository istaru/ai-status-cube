#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

extern int curPage;
void buildUi(lv_obj_t *scr);
void applyFrame();
void waitingUpdate();
void showPage(int which);
void backlightInit();
void backlightSet(int pct);
