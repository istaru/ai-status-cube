#pragma once
#include <lvgl.h>
#include "state_frame_types.h"

lv_obj_t *overviewCreate(lv_obj_t *parent);
void overviewUpdate(const OverviewFrame &frame);

#ifndef OVERVIEW_DEMO
#define OVERVIEW_DEMO 0
#endif
#if OVERVIEW_DEMO
void overviewDemo(lv_obj_t *parent);
#endif
