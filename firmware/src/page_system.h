#pragma once
#include <lvgl.h>
#include "state_frame_types.h"

lv_obj_t *systemCreate(lv_obj_t *parent);
void systemUpdate(const SystemFrame &frame);

#ifndef SYSTEM_DEMO
#define SYSTEM_DEMO 0
#endif
#if SYSTEM_DEMO
void systemDemo(lv_obj_t *parent);
#endif
