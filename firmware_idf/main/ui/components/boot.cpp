#include "boot.h"

#include "nvs.h"

#include "esp_log.h"
#include "colors.h"
#include "util.h"
#include "../fonts/custom_fonts.h"

static const char *TAG = "boot";

// 开机动画（A11）：纯黑底 + 一枚纯白 YOY 字标，无辉光、无方框。字形取工作态字母脸
// 同款像素字（Press Start 2P）但静态不轮播；press_start_40 下 "YOY" 宽 120px
// （屏宽 37.5%）、高 40px，正中居中。
// 时间轴（总长不固定，见 web/cube_preview.html 的 .boot）：
//   0→400ms    整层淡入
//   0→1700ms   logo 缩放 .6→1，ease_out（主戏，慢到看得清）
//   1700ms→    定格不动，等 until() 点头（即等采集器首帧）
//              最早 2600ms 收尾（首帧秒到时就是原来那 3 秒的节拍）
//              最晚 holdCapMs 收尾（封顶，超时说明真出事了）
//   +400ms     淡出
// 注意：全程阻塞，这段时间实打实加在开机时间上——但它同时也是在联网等数据，
// 不再是白等：以前是「先干等 3 秒动画，再去连网」，现在两件事并成了一件。

static void bootZoomCb(void *obj, int32_t v) {
  lv_obj_set_style_transform_zoom((lv_obj_t *)obj, v, LV_PART_MAIN);
}
static void bootOpaCb(void *obj, int32_t v) {
  lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)v, LV_PART_MAIN);
}

// 最短定格终点：首帧秒到时也留住这个节拍，观感与改动前的 3 秒完全一致
static const uint32_t kHoldFloorMs = 2600;
static const uint32_t kFadeMs = 400;

static void bootPump(uint32_t startMs, uint32_t untilMs) {
  while (millis() - startMs < untilMs) {
    lv_timer_handler();
    delay(5);
  }
}

// 泵到 until() 点头，或到封顶为止。注意 until() 每轮都要照调（它同时负责轮询
// 网络、消费状态帧），只是 kHoldFloorMs 之前不采纳它的结论——免得首帧来得太快、
// 缩放主戏还没演完就被掐掉。所以别把它写成 elapsed >= kHoldFloorMs && until()：
// 短路求值会让开机头两秒一次网都不轮，正好把这次改动想省的时间又赔回去。
static void bootHold(uint32_t startMs, BootHoldFn until, uint32_t capMs) {
  while (true) {
    uint32_t elapsed = millis() - startMs;
    if (elapsed >= capMs) return;
    bool ready = until ? until() : true;
    if (ready && elapsed >= kHoldFloorMs) return;
    lv_timer_handler();
    delay(5);
  }
}

void playBoot(uint16_t logoColor, BootHoldFn until, uint32_t holdCapMs) {
  uint32_t t0 = millis();
  // 不等人时封顶就是下界，退化成原来的固定节拍
  uint32_t cap = until ? holdCapMs : kHoldFloorMs;
  if (cap < kHoldFloorMs) cap = kHoldFloorMs;

  // 挂在顶层且建得最晚，确保开机动画覆盖横幅等常驻叠加层。
  lv_obj_t *ov = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(ov);
  lv_obj_set_size(ov, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(ov, lv565(SCREEN_BG), LV_PART_MAIN);  // 纯黑，见 colors.h
  lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_opa(ov, LV_OPA_TRANSP, LV_PART_MAIN);

  // 字标＝工作态字母脸同款像素字（Press Start 2P），但静态不轮播、无方框、无辉光。
  // 像素字每字符宽 = 字号，40 档下 "YOY" 正好 120px 宽 × 40px 高。
  lv_obj_t *logo = lv_label_create(ov);
  lv_obj_set_style_text_font(logo, &lv_font_press_start_40, LV_PART_MAIN);
  lv_obj_set_style_text_color(logo, lv565(logoColor), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(logo, 0, LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_x(logo, LV_PCT(50), LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_y(logo, LV_PCT(50), LV_PART_MAIN);
  lv_label_set_text(logo, "YOY");
  lv_obj_center(logo);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, ov);
  lv_anim_set_exec_cb(&a, bootOpaCb);
  lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_time(&a, 400);
  lv_anim_start(&a);

  lv_anim_t z;
  lv_anim_init(&z);
  lv_anim_set_var(&z, logo);
  lv_anim_set_exec_cb(&z, bootZoomCb);
  lv_anim_set_values(&z, 154, 256);  // 0.6 → 1.0 倍（256 = 原始尺寸）
  lv_anim_set_time(&z, 1700);
  lv_anim_set_path_cb(&z, lv_anim_path_ease_out);
  lv_anim_start(&z);

  bootHold(t0, until, cap);

  uint32_t fadeStart = millis();
  lv_anim_t fo;
  lv_anim_init(&fo);
  lv_anim_set_var(&fo, ov);
  lv_anim_set_exec_cb(&fo, bootOpaCb);
  lv_anim_set_values(&fo, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_time(&fo, kFadeMs);
  lv_anim_start(&fo);
  bootPump(fadeStart, kFadeMs);  // 定格长度不定，淡出按「从现在起」算

  lv_obj_del(ov);
  lv_timer_handler();
}

// ---- 节日彩蛋：不加元素、不换文案，只把字标从纯白换成节日色 ----
// 开机动画是渲染端本地行为，daemon 不参与；日期集合以此处为准。
struct BootEgg {
  uint8_t month;
  uint8_t day;
  uint16_t color;
};
static const BootEgg kBootEggs[] = {
    {1, 1, DANGER},    // 新年 → 红
    {10, 24, COD},     // 程序员节 → 终端绿
    {12, 25, GOOD},    // 圣诞 → 圣诞绿
};

static uint16_t bootEggColor(uint8_t month, uint8_t day) {
  for (const BootEgg &egg : kBootEggs) {
    if (egg.month == month && egg.day == day) return egg.color;
  }
  return NAME_ON;  // 非彩蛋日：纯白
}

// NVS 复用配网那套命名空间（ns="aicube"，见 wifi_provisioning.h）
static const char *kBootNs = "aicube";
static const char *kKeyMonth = "boot_m";
static const char *kKeyDay = "boot_d";

// 已落 NVS 的日期缓存：只有收到不同的日期才真正写 flash
static uint8_t lastWrittenMonth = 0;
static uint8_t lastWrittenDay = 0;
static bool eggPlayedThisBoot = false;

// Preferences → nvs API（迁移）：只读开一次取日期；写只在日期变化时发生。
static void bootReadDates() {
  lastWrittenMonth = 0;
  lastWrittenDay = 0;
  nvs_handle_t h;
  if (nvs_open(kBootNs, NVS_READONLY, &h) == ESP_OK) {
    nvs_get_u8(h, kKeyMonth, &lastWrittenMonth);
    nvs_get_u8(h, kKeyDay, &lastWrittenDay);
    nvs_close(h);
  }
}

static void bootWriteDate(uint8_t month, uint8_t day) {
  nvs_handle_t h;
  if (nvs_open(kBootNs, NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_u8(h, kKeyMonth, month);
    nvs_set_u8(h, kKeyDay, day);
    nvs_commit(h);
    nvs_close(h);
  }
}

void playBootFromLastSeenDate(BootHoldFn until, uint32_t holdCapMs) {
  bootReadDates();
  uint16_t color = bootEggColor(lastWrittenMonth, lastWrittenDay);
  if (color != NAME_ON) eggPlayedThisBoot = true;
  ESP_LOGI(TAG, "开机动画：上次日期 %u-%u，字标色 0x%04X", lastWrittenMonth, lastWrittenDay, color);
  playBoot(color, until, holdCapMs);
}

void bootNoteDate(uint8_t month, uint8_t day) {
  if (month == 0 || day == 0) return;

  if (month != lastWrittenMonth || day != lastWrittenDay) {
    bootWriteDate(month, day);
    lastWrittenMonth = month;
    lastWrittenDay = day;
    ESP_LOGI(TAG, "记录上次日期 %u-%u", month, day);
  }

  // 当天第一次开机时，开机动画是按"上次见到的日期"播的（多半是纯白）。
  // 这里拿到真实日期后补播一次，设备像是"想起来今天是什么日子"。
  if (eggPlayedThisBoot) return;
  uint16_t color = bootEggColor(month, day);
  if (color == NAME_ON) return;
  eggPlayedThisBoot = true;
  ESP_LOGI(TAG, "彩蛋日补播开机动画（%u-%u）", month, day);
  playBoot(color);  // 补播不定格：能走到这里说明首帧已经到了，没有可等的东西
}
