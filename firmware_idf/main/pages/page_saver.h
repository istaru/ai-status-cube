#pragma once
#include <lvgl.h>

lv_obj_t *saverCreate(lv_obj_t *parent);
void saverUpdate(const char *time);

#ifndef SAVER_DEMO
#define SAVER_DEMO 0
#endif
#if SAVER_DEMO
void saverDemo(lv_obj_t *parent);
#endif
