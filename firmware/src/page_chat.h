#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

lv_obj_t *chatCreate(lv_obj_t *parent);
void chatUpdate(JsonObjectConst chat, const char *footDate, const char *footTime);

#ifndef CHAT_DEMO
#define CHAT_DEMO 0
#endif
#if CHAT_DEMO
void chatDemo(lv_obj_t *parent);
#endif
