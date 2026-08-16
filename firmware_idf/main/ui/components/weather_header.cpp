#include "weather_header.h"

#include <string>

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

static void weatherOpa(void *var, int32_t v) {
  lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, LV_PART_MAIN);
}

static void weatherFadeReady(lv_anim_t *a) {
  lv_obj_t *obj = (lv_obj_t *)a->var;
  if (lv_obj_get_style_opa(obj, LV_PART_MAIN) == LV_OPA_TRANSP)
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static void weatherFade(bool show) {
  if (!weatherLabel) return;
  lv_anim_del(weatherLabel, weatherOpa);
  if (!show && lv_obj_has_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN)) return;
  if (show && lv_obj_has_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN)) {
    lv_obj_set_style_opa(weatherLabel, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN);
  }
  lv_opa_t from = lv_obj_get_style_opa(weatherLabel, LV_PART_MAIN);
  if (show && from == LV_OPA_COVER) return;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, weatherLabel);
  lv_anim_set_exec_cb(&a, weatherOpa);
  lv_anim_set_values(&a, from, show ? LV_OPA_COVER : LV_OPA_TRANSP);
  lv_anim_set_time(&a, 160);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_ready_cb(&a, weatherFadeReady);
  lv_anim_start(&a);
}

std::string weatherText(const std::string &city, const std::string &description,
                        int temperature, int minimum, int maximum, bool includeDescription) {
  std::string value = city;
  if (includeDescription) value += " " + description + " ";
  value += std::to_string(temperature) + "°(" + std::to_string(minimum) + "°~" +
           std::to_string(maximum) + "°)";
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
  lv_obj_set_style_opa(weatherLabel, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_add_flag(weatherLabel, LV_OBJ_FLAG_HIDDEN);
}

void weatherHeaderUpdate(const WeatherStatusFrame &frame) {
  if (!weatherLabel) return;
  // allowed 必须在这里也判一次：数据每秒来一帧，只在切页时隐藏会被下一帧顶出来
  if (!allowed || !frame.available) {
    weatherFade(false);
    return;
  }
  const WeatherFrame &weather = frame.weather;
  std::string city = textString(weather.city);
  std::string description = textString(weather.description);
  std::string full = weatherText(city, description, weather.temperature,
                                 weather.minimum, weather.maximum, true);
  bool includeDescription = lv_txt_get_width(
      full.c_str(), full.length(), smallLatinFont(), 0, LV_TEXT_FLAG_NONE) <= kTextBudget;
  std::string display = includeDescription
                            ? full
                            : weatherText(city, description, weather.temperature,
                                          weather.minimum, weather.maximum, false);
  lv_label_set_text(weatherLabel, display.c_str());
  // 底衬宽度跟着文字走（与页脚一致），内容变了要重新贴左上角
  lv_obj_align(weatherLabel, LV_ALIGN_TOP_LEFT, 6, 6);
  weatherFade(true);
}

void weatherHeaderSetVisible(bool visible) {
  allowed = visible;
  if (weatherLabel && !visible) weatherFade(false);
}
