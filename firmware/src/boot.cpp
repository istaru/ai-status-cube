#include "boot.h"
#include "colors.h"
#include "face.h"

#ifndef BOOT_EGG
#define BOOT_EGG 0
#endif

#include <esp_heap_caps.h>

static void bootZoomCb(void *obj, int32_t v) {
  lv_obj_set_style_transform_zoom((lv_obj_t *)obj, v, LV_PART_MAIN);
}
static void bootOpaCb(void *obj, int32_t v) {
  lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)v, LV_PART_MAIN);
}

static void bootPump(uint32_t startMs, uint32_t untilMs) {
  while (millis() - startMs < untilMs) {
    lv_timer_handler();
    delay(5);
  }
}

void playBoot() {
  uint32_t t0 = millis();

  lv_obj_t *ov = lv_obj_create(lv_scr_act());
  lv_obj_remove_style_all(ov);
  lv_obj_set_size(ov, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(ov, lv565(C565(0x03, 0x04, 0x05)), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(ov, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(ov, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(ov, 9, LV_PART_MAIN);
  lv_obj_set_style_opa(ov, LV_OPA_TRANSP, LV_PART_MAIN);

  lv_obj_t *logo = lv_label_create(ov);
  lv_obj_set_style_text_font(logo, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_set_style_text_color(logo, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(logo, 6, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(logo, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_shadow_width(logo, 10, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(logo, LV_OPA_70, LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_x(logo, LV_PCT(50), LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_y(logo, LV_PCT(50), LV_PART_MAIN);
  lv_label_set_text(logo, "AI CUBE");

  lv_obj_t *face = faceCreate(ov, 48);
  faceUpdate(face, "sleep", false, CLA, 0);

  lv_obj_t *msg = lv_label_create(ov);
  lv_obj_set_style_text_font(msg, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(msg, lv565(TEXT_C), LV_PART_MAIN);
  lv_obj_set_height(msg, (lv_coord_t)lv_font_noto_sc_12.line_height);
  lv_label_set_text(msg, "");

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, ov);
  lv_anim_set_exec_cb(&a, bootOpaCb);
  lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_time(&a, 350);
  lv_anim_start(&a);

  lv_anim_t z;
  lv_anim_init(&z);
  lv_anim_set_var(&z, logo);
  lv_anim_set_exec_cb(&z, bootZoomCb);
  lv_anim_set_values(&z, 154, 256);
  lv_anim_set_time(&z, 700);
  lv_anim_set_path_cb(&z, lv_anim_path_ease_out);
  lv_anim_start(&z);

  bootPump(t0, 500);
  faceUpdate(face, "work", true, CLA, 0);
  bootPump(t0, 1000);
  faceUpdate(face, "work", true, CLA, 3);
  lv_label_set_text(msg, BOOT_EGG ? "1024 程序员节快乐！" : "你好！");

  bootPump(t0, 2300);
  lv_anim_t fo;
  lv_anim_init(&fo);
  lv_anim_set_var(&fo, ov);
  lv_anim_set_exec_cb(&fo, bootOpaCb);
  lv_anim_set_values(&fo, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_time(&fo, 300);
  lv_anim_start(&fo);
  bootPump(t0, 2600);

  lv_img_dsc_t *fdsc = lv_canvas_get_img(face);
  void *fbuf = (fdsc && fdsc->data) ? (void *)fdsc->data : nullptr;
  lv_obj_del(ov);
  if (fbuf) heap_caps_free(fbuf);
  lv_timer_handler();
}
