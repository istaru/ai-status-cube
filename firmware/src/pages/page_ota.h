#pragma once

#include <lvgl.h>

// OTA 升级页（E2）：升级期间全屏接管，页眉页脚一并让位（见 page_chrome.h）。
// 排版基准是 docs/sim_cube_preview.html 的 .ota-page，改动两边要同步。
lv_obj_t *otaPageCreate(lv_obj_t *parent);

// 每帧调。内部读 ota.h 的状态，自己决定显示进度还是失败。
void otaPageUpdate();
