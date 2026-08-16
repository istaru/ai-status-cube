#pragma once
#include <lvgl.h>
#include "state_frame_types.h"

lv_obj_t *chatCreate(lv_obj_t *parent);
void chatUpdate(const ChatFrame &frame);

// 唤醒后立即显示本地占位提示；daemon 的真实对话帧到达后会覆盖它。
void chatShowWakePrompt();
void chatShowSpeakerTestStatus(const char *text);

#ifndef CHAT_DEMO
#define CHAT_DEMO 0
#endif
#if CHAT_DEMO
void chatDemo(lv_obj_t *parent);
#endif
