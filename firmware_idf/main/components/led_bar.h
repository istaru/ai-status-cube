#pragma once
#include <lvgl.h>

lv_obj_t *ledBarCreate(lv_obj_t *parent, int nSeg, int segW, int segH, int gap);
void ledBarUpdate(lv_obj_t *bar, int onN, lv_color_t onColor, bool hot);

#ifndef LEDBAR_DEMO
#define LEDBAR_DEMO 0
#endif
#if LEDBAR_DEMO
void ledBarDemo(lv_obj_t *parent);
#endif
