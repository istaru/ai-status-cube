#pragma once
#include <lvgl.h>

#include "state_frame_types.h"

// 页脚（总览 / 对话字幕两页共用的那一枚）：
//   2026-07-21 周二 · 00:41:23
// 三页以前各写一份、样式还各不相同（字体、颜色、有没有底衬都不一样），
// 现在统一到这里，取原总览页那一版：深色圆角底衬 + 带中文回退的小字。
// 底衬是被总览页逼出来的——页脚压在彩色工具卡片上，没底衬会糊成一团；
// 另两页背景纯黑，带上底衬没有损失。像素基准见 docs/sim_cube_preview.html
// 的 .page-foot。

// 在 parent 上建一枚页脚并返回它，位置已对齐（底部居中）。
lv_obj_t *footerCreate(lv_obj_t *parent);

// 每帧更新。date/time 任一为空就只显示另一个，都空则整条留空。
void footerUpdate(lv_obj_t *footer, const FooterFrame &frame);
