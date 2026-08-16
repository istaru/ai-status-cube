#pragma once
#include <lvgl.h>

// 原固件在 lv_conf.h 用 LV_FONT_CUSTOM_DECLARE 声明这批自定义字体（思源黑体
// 中文回退 + Press Start 2P 像素字体）；IDF 的 lv_conf.h 由 Kconfig 生成、
// 没有这个宏，在这里统一声明。定义在各 .c 字体文件里，已编进 SRCS。
LV_FONT_DECLARE(lv_font_noto_sc_12)
LV_FONT_DECLARE(lv_font_noto_sc_14)
LV_FONT_DECLARE(lv_font_press_start_8)
LV_FONT_DECLARE(lv_font_press_start_12)
LV_FONT_DECLARE(lv_font_press_start_16)
LV_FONT_DECLARE(lv_font_press_start_20)
LV_FONT_DECLARE(lv_font_press_start_40)
