#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

lv_obj_t *overviewCreate(lv_obj_t *parent);
void overviewUpdate(JsonArrayConst tools, const char *footDate, const char *footTime);

#ifndef OVERVIEW_DEMO
#define OVERVIEW_DEMO 0
#endif
#if OVERVIEW_DEMO
void overviewDemo(lv_obj_t *parent);
#endif
