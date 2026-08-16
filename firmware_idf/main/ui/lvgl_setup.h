#pragma once
#include <lvgl.h>

extern lv_obj_t *statusLabel;

void lvglInit();
void setStatus(const char *txt);
void backlightInit();
void backlightSet(int pct);
