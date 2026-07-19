#include "page_clock.h"
#include "colors.h"
#include "page_saver.h"
#include "text_view_string.h"

static String clockWeekday(const char *dateCn) {
  String d(dateCn ? dateCn : "");
  int sp = d.lastIndexOf(' ');
  return sp >= 0 ? d.substring(sp + 1) : "";
}

static lv_obj_t *clkPage = nullptr, *clkDate = nullptr, *clkTime = nullptr, *clkWx = nullptr;

lv_obj_t *clockCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(page, 4, LV_PART_MAIN);
  clkPage = page;

  clkDate = lv_label_create(page);
  lv_obj_set_style_text_font(clkDate, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(clkDate, lv565(CLK_DATE), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(clkDate, 2, LV_PART_MAIN);

  clkTime = lv_label_create(page);
  lv_obj_set_style_text_font(clkTime, &lv_font_montserrat_48, LV_PART_MAIN);
  lv_obj_set_style_text_color(clkTime, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_pad_ver(clkTime, 4, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(clkTime, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_shadow_width(clkTime, 16, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(clkTime, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(clkTime, LV_OPA_40, LV_PART_MAIN);

  clkWx = lv_label_create(page);
  lv_obj_set_style_text_font(clkWx, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(clkWx, lv565(CLK_WX), LV_PART_MAIN);
  lv_label_set_recolor(clkWx, true);
  return page;
}

void clockUpdate(const ClockFrame &frame) {
  if (!clkPage) return;

  String dateCn = textString(frame.dateChinese);
  String head = textString(frame.dateAscii);
  int sp = head.indexOf(' ');
  if (sp > 0) head = head.substring(0, sp);
  String wd = clockWeekday(dateCn.c_str());
  String dateRow = head;
  if (wd.length()) { dateRow += " \xC2\xB7 "; dateRow += wd; }
  lv_label_set_text(clkDate, dateRow.c_str());

  String time = textString(frame.time);
  lv_label_set_text(clkTime, time.length() ? time.c_str() : "--:--");

  if (!frame.hasWeather) {
    lv_obj_add_flag(clkWx, LV_OBJ_FLAG_HIDDEN);
  } else {
    const WeatherFrame &weather = frame.weather;
    int temp = weather.temperature, tmin = weather.minimum, tmax = weather.maximum;
    String wx = textString(weather.city);
    if (wx.length()) wx += " \xC2\xB7 ";
    wx += textString(weather.description);
    wx += " \xC2\xB7 ";
    wx += "#cfd8e6 " + String(temp) + "\xC2\xB0#";
    wx += "\xEF\xBC\x88" + String(tmin) + "\xC2\xB0~" + String(tmax) + "\xC2\xB0\xEF\xBC\x89";
    lv_label_set_text(clkWx, wx.c_str());
    lv_obj_clear_flag(clkWx, LV_OBJ_FLAG_HIDDEN);
  }
}

#if CLOCK_DEMO
void clockDemo(lv_obj_t *parent) {
  clockCreate(parent);
  ClockFrame frame;
  frame.dateAscii = {"07-16 WED", 9}; frame.time = {"14:32", 5};
  frame.hasWeather = true;
  frame.weather = {{"\xE6\xB7\xB1\xE5\x9C\xB3", 6}, {"\xE5\xA4\x9A\xE4\xBA\x91", 6}, 31, 26, 33};
  clockUpdate(frame);
}
#endif
