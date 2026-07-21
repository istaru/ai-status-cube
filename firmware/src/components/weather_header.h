#pragma once

#include <lvgl.h>

#include "state_frame_types.h"

// 全局左上角天气栏；过宽时只隐藏天气描述及其两侧空格。
void weatherHeaderCreate(lv_obj_t *parent);
void weatherHeaderUpdate(const WeatherStatusFrame &frame);

// 对话页要满屏，切到那一页时整块压下去；见 pages/page_chrome.h
void weatherHeaderSetVisible(bool visible);

