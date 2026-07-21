#include "weather_header.h"

#include <Arduino.h>

#include "colors.h"
#include "font_fallback.h"
#include "text_view_string.h"

namespace {
// 163 是整块（含底衬左右内衬）的宽度预算，文字本身可用 163 - 8*2
constexpr lv_coord_t kMaxWidth = 163;
constexpr lv_coord_t kPadHor = 8;
constexpr lv_coord_t kTextBudget = kMaxWidth - kPadHor * 2;
lv_obj_t *weatherLabel = nullptr;
bool allowed = true;

String weatherText(const String &city, const String &description,
                   int temperature, int minimum, int maximum, bool includeDescription) {
  String value = city;
  if (includeDescription) value += " " + description + " ";
  value += String(temperature) + "°(" + String(minimum) + "°~" +
           String(maximum) + "°)";
  return value;
}
}  // namespace

void weatherHeaderCreate(lv_obj_t *parent) {
  weatherLabel = lv_label_create(parent);
  // 样式与页脚 components/footer.cpp 完全一致：同字体、同单色、同样不画底衬。
  // smallLatinFont 是 Montserrat 10（自带 °）+ 思源黑体回退（城市/天气描述是中文）。
  lv_obj_set_style_text_font(weatherLabel, smallLatinFont(), LV_PART_MAIN);
  lv_obj_set_style_text_color(weatherLabel, lv565(FOOT_C), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(weatherLabel, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_pad_hor(weatherLabel, kPadHor, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(weatherLabel, 2, LV_PART_MAIN);
  lv_obj_set_style_text_align(weatherLabel, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  lv_obj_align(weatherLabel, LV_ALIGN_TOP_LEFT, 6, 6);
  lv_obj_add_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN);
}

void weatherHeaderUpdate(const WeatherStatusFrame &frame) {
  if (!weatherLabel) return;
  // allowed 必须在这里也判一次：数据每秒来一帧，只在切页时隐藏会被下一帧顶出来
  if (!allowed || !frame.available) {
    lv_obj_add_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const WeatherFrame &weather = frame.weather;
  String city = textString(weather.city);
  String description = textString(weather.description);
  String full = weatherText(city, description, weather.temperature,
                            weather.minimum, weather.maximum, true);
  bool includeDescription = lv_txt_get_width(
      full.c_str(), full.length(), smallLatinFont(), 0, LV_TEXT_FLAG_NONE) <= kTextBudget;
  String display = includeDescription
                       ? full
                       : weatherText(city, description, weather.temperature,
                                     weather.minimum, weather.maximum, false);
  lv_label_set_text(weatherLabel, display.c_str());
  // 底衬宽度跟着文字走（与页脚一致），内容变了要重新贴左上角
  lv_obj_align(weatherLabel, LV_ALIGN_TOP_LEFT, 6, 6);
  lv_obj_clear_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN);
}

void weatherHeaderSetVisible(bool visible) {
  allowed = visible;
  if (weatherLabel && !visible) lv_obj_add_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN);
}
