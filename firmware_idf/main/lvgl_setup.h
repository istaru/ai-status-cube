#pragma once
#include <TFT_eSPI.h>
#include <lvgl.h>

extern TFT_eSPI tft;
extern lv_obj_t *statusLabel;

void lvglInit();
void setStatus(const char *txt);
void backlightInit();
void backlightSet(int pct);
