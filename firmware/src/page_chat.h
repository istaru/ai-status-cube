#pragma once
#include <lvgl.h>
#include "state_frame_types.h"

lv_obj_t *chatCreate(lv_obj_t *parent);
void chatUpdate(const ChatFrame &frame);

#ifndef CHAT_DEMO
#define CHAT_DEMO 0
#endif
#if CHAT_DEMO
void chatDemo(lv_obj_t *parent);
#endif
