#include "overlays.h"
#include "colors.h"
#include "lvgl_setup.h"
#include "text_view_string.h"

static const int MOON_S = 12;
static lv_obj_t   *bannerLbl  = nullptr;
static lv_obj_t   *moonCv     = nullptr;
static lv_timer_t *bannerBlink = nullptr;
static bool        bannerWarn = false;
static bool        blinkDim   = false;

static void bannerBlinkCb(lv_timer_t *) {
  if (!bannerLbl || !bannerWarn) return;
  blinkDim = !blinkDim;
  lv_opa_t o = blinkDim ? (lv_opa_t)(LV_OPA_COVER * 35 / 100) : LV_OPA_COVER;
  lv_obj_set_style_bg_opa(bannerLbl, o, LV_PART_MAIN);
  lv_obj_set_style_text_opa(bannerLbl, o, LV_PART_MAIN);
}

void overlaysCreate() {
  lv_obj_t *top = lv_layer_top();
  lv_obj_clear_flag(top, LV_OBJ_FLAG_SCROLLABLE);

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

  moonCv = lv_canvas_create(top);
  lv_obj_remove_style_all(moonCv);
  size_t mb = LV_CANVAS_BUF_SIZE_TRUE_COLOR_ALPHA(MOON_S, MOON_S);
  lv_color_t *buf = (lv_color_t *)heap_caps_malloc(mb, MALLOC_CAP_SPIRAM);
  if (!buf) buf = (lv_color_t *)heap_caps_malloc(mb, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (buf) {
    lv_canvas_set_buffer(moonCv, buf, MOON_S, MOON_S, LV_IMG_CF_TRUE_COLOR_ALPHA);
    lv_canvas_fill_bg(moonCv, lv_color_black(), LV_OPA_TRANSP);
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE; d.bg_opa = LV_OPA_COVER;
    d.bg_color = lv565(MOON_C);
    lv_canvas_draw_rect(moonCv, 1, 1, 10, 10, &d);
    d.bg_color = lv565(SCREEN_BG);
    lv_canvas_draw_rect(moonCv, 3, 0, 10, 10, &d);
  }
  lv_obj_align(moonCv, LV_ALIGN_TOP_RIGHT, -7, 4);
  lv_obj_add_flag(moonCv, LV_OBJ_FLAG_HIDDEN);

  bannerBlink = lv_timer_create(bannerBlinkCb, 550, nullptr);
}

void overlaysUpdate(const OverlayFrame &frame) {
  if (bannerLbl) {
    if (!frame.hasAlert) {
      lv_obj_add_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN);
      bannerWarn = false;
    } else {
      bool warn = frame.warning;
      bannerWarn = warn;
      lv_obj_set_style_bg_color(bannerLbl, lv565(warn ? DANGER : GOOD), LV_PART_MAIN);
      lv_obj_set_style_text_color(bannerLbl, lv565(warn ? BANNER_WARN_FG : BANNER_OK_FG), LV_PART_MAIN);
      String alertText = textString(frame.alertText);
      lv_label_set_text(bannerLbl, alertText.c_str());
      blinkDim = false;
      lv_obj_set_style_bg_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_style_text_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_clear_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN);
      lv_obj_align(bannerLbl, LV_ALIGN_TOP_MID, 0, 0);
    }
  }
  if (moonCv) {
    if (frame.brightness < 100) lv_obj_clear_flag(moonCv, LV_OBJ_FLAG_HIDDEN);
    else                  lv_obj_add_flag(moonCv, LV_OBJ_FLAG_HIDDEN);
  }
  backlightSet(frame.brightness);
}

#if OVERLAYS_DEMO
void overlaysDemo() {
  const char *text = "\xE7\x94\xB5\xE9\x87\x8F 18%\xEF\xBC\x8C\xE8\xAF\xB7\xE5\x85\x85\xE7\x94\xB5";
  OverlayFrame frame{true, true, {text, strlen(text)}, 25};
  overlaysUpdate(frame);
}
#endif
