#include "footer.h"

#include <string>

#include "../colors.h"
#include "../text_view_string.h"
#include "font_fallback.h"

namespace {
// Montserrat 是比例字体，'1' 比 '0' 窄——秒位一跳，底衬宽度就跟着伸缩（实测抖 6px）。
// 预览页靠 .screen 上的 CSS font-variant-numeric: tabular-nums 规避，点阵字库没有
// 这个特性，所以这里手动等效：宽度一律按"最宽的那个数字"折算，与实际数字无关。
char widestDigit(const lv_font_t *font) {
  char widest = '0';
  uint16_t best = 0;
  for (char d = '0'; d <= '9'; ++d) {
    uint16_t w = lv_font_get_glyph_width(font, (uint32_t)d, 0);
    if (w > best) { best = w; widest = d; }
  }
  return widest;
}

// 把所有数字换成最宽的那个再量宽度，得到与具体数字无关的稳定宽度
lv_coord_t stableTextWidth(const std::string &text, const lv_font_t *font) {
  const char pad = widestDigit(font);
  std::string metric;
  metric.reserve(text.length());
  const char *raw = text.c_str();
  for (size_t i = 0; i < text.length(); ++i) {
    metric += (raw[i] >= '0' && raw[i] <= '9') ? pad : raw[i];
  }
  return lv_txt_get_width(metric.c_str(), metric.length(), font, 0, LV_TEXT_FLAG_NONE);
}
}  // namespace

lv_obj_t *footerCreate(lv_obj_t *parent) {
  lv_obj_t *lbl = lv_label_create(parent);
  lv_obj_add_flag(lbl, LV_OBJ_FLAG_IGNORE_LAYOUT);  // 总览页是网格布局，页脚不参与
  // smallLatinFont 带思源黑体回退：星期是中文（"周二"），裸拉丁字体会渲染成空白
  lv_obj_set_style_text_font(lbl, smallLatinFont(), LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl, lv565(FOOT_C), LV_PART_MAIN);
  // 不画底衬，直接压在页面背景上。内衬保留，宽度度量与定位跟着它走
  lv_obj_set_style_bg_opa(lbl, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_pad_hor(lbl, 8, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(lbl, 2, LV_PART_MAIN);
  // 宽度由 footerUpdate 按"最宽数字"钉死，文字在底衬里居中
  lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -5);
  lv_label_set_text(lbl, "");
  return lbl;
}

void footerUpdate(lv_obj_t *footer, const FooterFrame &frame) {
  if (!footer) return;
  std::string text = textString(frame.date);
  std::string time = textString(frame.time);
  if (text.length() && time.length()) text += " ";
  text += time;
  lv_label_set_text(footer, text.c_str());
  // 宽度按"最宽数字"折算，秒位跳动不会让底衬伸缩；日期换天等真的变了才会变。
  // set_width 设的是整个盒子，左右内衬要加回去，否则文字放不下会折行。
  const lv_coord_t padLeft = lv_obj_get_style_pad_left(footer, LV_PART_MAIN);
  const lv_coord_t padRight = lv_obj_get_style_pad_right(footer, LV_PART_MAIN);
  const lv_font_t *font = lv_obj_get_style_text_font(footer, LV_PART_MAIN);
  lv_obj_set_width(footer, stableTextWidth(text, font) + padLeft + padRight);
  lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, -5);
}
