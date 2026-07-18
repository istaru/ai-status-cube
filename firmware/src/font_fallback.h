#pragma once

#include <lvgl.h>

// 保留 Montserrat 10 的西文字形；遇到中点、中文等缺字时回退到 Noto SC。
const lv_font_t *smallLatinFont();
