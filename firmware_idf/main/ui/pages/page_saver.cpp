#include "page_saver.h"
#include "colors.h"
#include "../fonts/custom_fonts.h"

extern uint32_t animFrame;

static lv_opa_t breatheOpa(uint32_t frame, uint32_t phase, int loPct, int hiPct) {
  const uint32_t P = 6;
  uint32_t pos = (frame + phase) % P;
  uint32_t tri = pos <= P / 2 ? pos : P - pos;
  int pct = loPct + (hiPct - loPct) * (int)tri / (int)(P / 2);
  return (lv_opa_t)(pct * 255 / 100);
}

static lv_obj_t *svPage = nullptr, *svStars[3] = {}, *svRobot = nullptr, *svZz = nullptr, *svTime = nullptr;

static lv_obj_t *saverRow(lv_obj_t *parent, int padCol, lv_flex_align_t cross) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, cross, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, padCol, LV_PART_MAIN);
  return row;
}

lv_obj_t *saverCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(page, 10, LV_PART_MAIN);
  svPage = page;

  lv_obj_t *stars = saverRow(page, 26, LV_FLEX_ALIGN_CENTER);
  const char *glyph[3] = {"\xE2\x98\x85", "\xC2\xB7", "\xE2\x98\x86"};
  for (int i = 0; i < 3; i++) {
    lv_obj_t *l = lv_label_create(stars);
    lv_obj_set_style_text_font(l, &lv_font_noto_sc_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, lv565(SAVER_STAR), LV_PART_MAIN);
    lv_label_set_text(l, glyph[i]);
    svStars[i] = l;
  }

  lv_obj_t *row = saverRow(page, 4, LV_FLEX_ALIGN_END);
  svRobot = lv_label_create(row);
  lv_obj_set_style_text_font(svRobot, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_set_style_text_color(svRobot, lv565(SAVER_BOT), LV_PART_MAIN);
  lv_label_set_text(svRobot, "[-_-]");
  svZz = lv_label_create(row);
  lv_obj_set_style_text_font(svZz, &lv_font_montserrat_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(svZz, lv565(SAVER_STAR), LV_PART_MAIN);
  lv_label_set_text(svZz, "zZ");

  svTime = lv_label_create(page);
  lv_obj_set_style_text_font(svTime, &lv_font_montserrat_14, LV_PART_MAIN);
  lv_obj_set_style_text_color(svTime, lv565(SAVER_TIME), LV_PART_MAIN);
  return page;
}

void saverUpdate(const char *time) {
  if (!svPage) return;
  lv_label_set_text(svTime, (time && strlen(time)) ? time : "--:--");
  for (int i = 0; i < 3; i++)
    lv_obj_set_style_opa(svStars[i], breatheOpa(animFrame, i * 2, 25, 100), LV_PART_MAIN);
  lv_obj_set_style_opa(svRobot, breatheOpa(animFrame, 0, 35, 80), LV_PART_MAIN);
  lv_obj_set_style_opa(svZz, breatheOpa(animFrame, 0, 35, 80), LV_PART_MAIN);
}

#if SAVER_DEMO
void saverDemo(lv_obj_t *parent) {
  saverCreate(parent);
  saverUpdate("01:30");
}
#endif
