#include "overlays.h"

#include <string>

#include "colors.h"
#include "lvgl_setup.h"
#include "status_header.h"
#include "text_view_string.h"
#include "weather_header.h"
#include "../fonts/custom_fonts.h"

static lv_obj_t   *bannerLbl  = nullptr;
static lv_timer_t *bannerBlink = nullptr;
static bool        bannerWarn = false;
static bool        bannerVisible = false;
static bool        bannerFading = false;
static bool        blinkDim   = false;

static void bannerOpa(void *var, int32_t v) {
  lv_obj_t *obj = (lv_obj_t *)var;
  lv_opa_t opa = (lv_opa_t)v;
  lv_obj_set_style_bg_opa(obj, opa, LV_PART_MAIN);
  lv_obj_set_style_text_opa(obj, opa, LV_PART_MAIN);
}

static void bannerFade(bool show) {
  if (!bannerLbl) return;
  lv_anim_del(bannerLbl, bannerOpa);
  bannerFading = true;
  if (show) {
    if (lv_obj_has_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN)) {
      lv_obj_set_style_bg_opa(bannerLbl, LV_OPA_TRANSP, LV_PART_MAIN);
      lv_obj_set_style_text_opa(bannerLbl, LV_OPA_TRANSP, LV_PART_MAIN);
    }
    lv_obj_clear_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN);
  }
  lv_opa_t from = lv_obj_get_style_bg_opa(bannerLbl, LV_PART_MAIN);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, bannerLbl);
  lv_anim_set_exec_cb(&a, bannerOpa);
  lv_anim_set_values(&a, from, show ? LV_OPA_COVER : LV_OPA_TRANSP);
  lv_anim_set_time(&a, 200);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  lv_anim_set_ready_cb(&a, [](lv_anim_t *) { bannerFading = false; });
  lv_anim_start(&a);
}

static void bannerBlinkCb(lv_timer_t *) {
  if (!bannerLbl || !bannerWarn || bannerFading) return;
  blinkDim = !blinkDim;
  lv_opa_t o = blinkDim ? (lv_opa_t)(LV_OPA_COVER * 35 / 100) : LV_OPA_COVER;
  lv_obj_set_style_bg_opa(bannerLbl, o, LV_PART_MAIN);
  lv_obj_set_style_text_opa(bannerLbl, o, LV_PART_MAIN);
}

void overlaysCreate() {
  lv_obj_t *top = lv_layer_top();
  lv_obj_clear_flag(top, LV_OBJ_FLAG_SCROLLABLE);

  weatherHeaderCreate(top);
  statusHeaderCreate(top);

  bannerLbl = lv_label_create(top);
  lv_obj_set_width(bannerLbl, LV_PCT(100));
  lv_obj_set_style_text_font(bannerLbl, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_align(bannerLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(bannerLbl, 1, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(bannerLbl, 5, LV_PART_MAIN);
  lv_obj_set_style_pad_hor(bannerLbl, 0, LV_PART_MAIN);
  lv_obj_align(bannerLbl, LV_ALIGN_TOP_MID, 0, 0);
  lv_obj_add_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN);

  bannerBlink = lv_timer_create(bannerBlinkCb, 550, nullptr);
}

void overlaysUpdate(const OverlayFrame &frame) {
  if (bannerLbl) {
    if (!frame.hasAlert) {
      bannerWarn = false;
      if (bannerVisible) {
        bannerVisible = false;
        bannerFade(false);
      }
    } else {
      bool warn = frame.warning;
      bool wasVisible = bannerVisible;
      bool wasWarn = bannerWarn;
      bannerVisible = true;
      bannerWarn = warn;
      lv_obj_set_style_bg_color(bannerLbl, lv565(warn ? DANGER : GOOD), LV_PART_MAIN);
      lv_obj_set_style_text_color(bannerLbl, lv565(warn ? BANNER_WARN_FG : BANNER_OK_FG), LV_PART_MAIN);
      std::string alertText = textString(frame.alertText);
      lv_label_set_text(bannerLbl, alertText.c_str());
      if (!wasVisible) bannerFade(true);
      else if (wasWarn != warn) {
        blinkDim = false;
        lv_obj_set_style_bg_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_text_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
      }
      lv_obj_align(bannerLbl, LV_ALIGN_TOP_MID, 0, 0);
    }
  }
  // 夜间不再画角标：背光降到 25% 本身就是最强的信号，角标是纯冗余
  backlightSet(frame.brightness);
}

#if OVERLAYS_DEMO
void overlaysDemo() {
  const char *text = "\xE7\x94\xB5\xE9\x87\x8F 18%\xEF\xBC\x8C\xE8\xAF\xB7\xE5\x85\x85\xE7\x94\xB5";
  OverlayFrame frame{true, true, {text, strlen(text)}, 25};
  overlaysUpdate(frame);
}
#endif
