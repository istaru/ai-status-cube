#include "cnfont.h"
#include "colors.h"
#include "../fonts/custom_fonts.h"

#if CNFONT_DEMO
static void cnLine(lv_obj_t *col, const lv_font_t *font, const char *txt) {
  lv_obj_t *l = lv_label_create(col);
  lv_obj_set_style_text_font(l, font, LV_PART_MAIN);
  lv_obj_set_style_text_color(l, lv_color_hex(0xcfd8e6), LV_PART_MAIN);
  lv_label_set_text(l, txt);
}
void cnFontDemo(lv_obj_t *parent) {
  lv_obj_t *col = lv_obj_create(parent);
  lv_obj_remove_style_all(col);
  lv_obj_set_size(col, 320, 240);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(col, 4, LV_PART_MAIN);
  cnLine(col, &lv_font_noto_sc_14, "内存 · 深圳 · 多云 · 周三");
  cnLine(col, &lv_font_noto_sc_14, "2026年7月16日 周三 · 31°（26°~33°）");
  cnLine(col, &lv_font_noto_sc_14, "电量 18%，请充电");
  cnLine(col, &lv_font_noto_sc_12, "佑伊 · 回答中 · 聆听中 · 思考中");
  cnLine(col, &lv_font_noto_sc_12, "你 今天天气怎么样？");
  cnLine(col, &lv_font_noto_sc_12, "智 还在跑，上下文用了 62%");
  cnLine(col, &lv_font_noto_sc_12, "你好！程序员节快乐");
}
#endif
