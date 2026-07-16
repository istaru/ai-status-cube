#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

void overlaysCreate();
void overlaysUpdate(JsonObjectConst alert, int brightness);

#ifndef OVERLAYS_DEMO
#define OVERLAYS_DEMO 0
#endif
#if OVERLAYS_DEMO
void overlaysDemo();
#endif
