#pragma once
#include <lvgl.h>
#include "state_frame_types.h"

lv_obj_t *clockCreate(lv_obj_t *parent);
void clockUpdate(const ClockFrame &frame);

#ifndef CLOCK_DEMO
#define CLOCK_DEMO 0
#endif
#if CLOCK_DEMO
void clockDemo(lv_obj_t *parent);
#endif
