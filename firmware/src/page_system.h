#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

lv_obj_t *systemCreate(lv_obj_t *parent);
void systemUpdate(JsonObjectConst s, const char *footDate, const char *footTime);

#ifndef SYSTEM_DEMO
#define SYSTEM_DEMO 0
#endif
#if SYSTEM_DEMO
void systemDemo(lv_obj_t *parent);
#endif
