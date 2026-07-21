#pragma once

#include <lvgl.h>

#include "state_frame_types.h"

// 全局右上角状态栏：网速 / CPU / 内存，与页面同级常驻。
// 电量不在这里显示——低电与充满已经有横幅提醒，再放一格是冗余（2026-07-21 删）。
void statusHeaderCreate(lv_obj_t *parent);
void statusHeaderUpdate(const SystemStatusFrame &frame);

// 对话页要满屏，切到那一页时整块压下去；见 pages/page_chrome.h
void statusHeaderSetVisible(bool visible);

