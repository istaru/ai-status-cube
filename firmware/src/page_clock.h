#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

lv_obj_t *clockCreate(lv_obj_t *parent);
void clockUpdate(const char *dateCn, const char *dateAscii, const char *time, JsonObjectConst weather);

#ifndef CLOCK_DEMO
#define CLOCK_DEMO 0
#endif
#if CLOCK_DEMO
void clockDemo(lv_obj_t *parent);
#endif
