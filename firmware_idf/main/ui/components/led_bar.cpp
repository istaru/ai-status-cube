#include "led_bar.h"
#include "colors.h"

static const uint16_t LED_BORDER = C565(0x22, 0x28, 0x33);

lv_obj_t *ledBarCreate(lv_obj_t *parent, int nSeg, int segW, int segH, int gap) {
  lv_obj_t *bar = lv_obj_create(parent);
  lv_obj_remove_style_all(bar);
  lv_obj_set_size(bar, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(bar, gap, LV_PART_MAIN);

  for (int i = 0; i < nSeg; i++) {
    lv_obj_t *seg = lv_obj_create(bar);
    lv_obj_remove_style_all(seg);
    lv_obj_set_size(seg, segW, segH);
    lv_obj_clear_flag(seg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(seg, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(seg, lv565(LED_OFF), LV_PART_MAIN);
    lv_obj_set_style_border_width(seg, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(seg, lv565(LED_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_opa(seg, LV_OPA_60, LV_PART_MAIN);
  }
  return bar;
}

void ledBarUpdate(lv_obj_t *bar, int onN, lv_color_t onColor, bool hot) {
  if (!bar) return;
  lv_color_t oc = hot ? lv565(DANGER) : onColor;
  uint32_t n = lv_obj_get_child_cnt(bar);
  for (uint32_t i = 0; i < n; i++) {
    lv_obj_t *seg = lv_obj_get_child(bar, i);
    bool on = (int)i < onN;
    lv_obj_set_style_bg_color(seg, on ? oc : lv565(LED_OFF), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(seg, on ? 4 : 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_spread(seg, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(seg, oc, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(seg, on ? LV_OPA_50 : LV_OPA_TRANSP, LV_PART_MAIN);
  }
}

#if LEDBAR_DEMO
void ledBarDemo(lv_obj_t *parent) {
  lv_obj_t *bar = ledBarCreate(parent, 6, 6, 13, 2);
  lv_obj_center(bar);
  ledBarUpdate(bar, 4, lv565(CLA), /*hot=*/true);
}
#endif
