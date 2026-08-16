#include "page_ota.h"

#include "../colors.h"
#include "../ota.h"
#include "../fonts/custom_fonts.h"

// 骨架与等待页/配网页共用同一套（YOY 像素字标 + 中文提示行），只把信息行换成
// 进度条——三者都是「摆件正在做一件你得等它的事」，视觉语言保持一致。
// 排版基准：web/cube_preview.html 的 .ota-page。

namespace {
lv_obj_t *otaPage = nullptr;
lv_obj_t *otaTitle = nullptr;
lv_obj_t *otaBar = nullptr;
lv_obj_t *otaPct = nullptr;
lv_obj_t *otaWarn = nullptr;
lv_obj_t *otaWhy = nullptr;
lv_obj_t *otaHint = nullptr;
int lastPercent = -1;
bool lastFailed = false;
bool applied = false;
bool pendingFailed = false;
int32_t otaBarValue = 0;
int32_t otaBarTarget = 0;

void otaOpa(void *var, int32_t value) {
  lv_obj_set_style_opa(static_cast<lv_obj_t *>(var), static_cast<lv_opa_t>(value), LV_PART_MAIN);
}

void otaApplyMode(bool failed) {
  // 两组元素互斥显示，对应预览页的 [data-ota="run"] / [data-ota="fail"]
  lv_obj_t *runOnly[] = {otaBar, otaPct, otaWarn};
  lv_obj_t *failOnly[] = {otaWhy, otaHint};
  for (lv_obj_t *o : runOnly) {
    if (failed) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
  for (lv_obj_t *o : failOnly) {
    if (failed) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
  lv_label_set_text(otaTitle, failed
      // 升级失败，已回到旧版本 / 正在升级
      ? "\xE5\x8D\x87\xE7\xBA\xA7\xE5\xA4\xB1\xE8\xB4\xA5\xEF\xBC\x8C\xE5\xB7\xB2"
        "\xE5\x9B\x9E\xE5\x88\xB0\xE6\x97\xA7\xE7\x89\x88\xE6\x9C\xAC"
      : "\xE6\xAD\xA3\xE5\x9C\xA8\xE5\x8D\x87\xE7\xBA\xA7");
  if (!failed) {
    lastPercent = -1;
    otaBarValue = 0;
    otaBarTarget = 0;
    lv_bar_set_value(otaBar, 0, LV_ANIM_OFF);
  }
}

void otaFadeInReady(lv_anim_t *) {
  lv_obj_set_style_opa(otaPage, LV_OPA_COVER, LV_PART_MAIN);
}

void otaFadeOutReady(lv_anim_t *) {
  otaApplyMode(pendingFailed);
  lv_anim_t in;
  lv_anim_init(&in);
  lv_anim_set_var(&in, otaPage);
  lv_anim_set_exec_cb(&in, otaOpa);
  lv_anim_set_values(&in, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_time(&in, 160);
  lv_anim_set_path_cb(&in, lv_anim_path_ease_out);
  lv_anim_set_ready_cb(&in, otaFadeInReady);
  lv_anim_start(&in);
}

void otaTransition(bool failed) {
  pendingFailed = failed;
  lv_opa_t from = lv_obj_get_style_opa(otaPage, LV_PART_MAIN);
  lv_anim_del(otaPage, otaOpa);
  lv_anim_t out;
  lv_anim_init(&out);
  lv_anim_set_var(&out, otaPage);
  lv_anim_set_exec_cb(&out, otaOpa);
  lv_anim_set_values(&out, from, LV_OPA_TRANSP);
  lv_anim_set_time(&out, 120);
  lv_anim_set_path_cb(&out, lv_anim_path_ease_out);
  lv_anim_set_ready_cb(&out, otaFadeOutReady);
  lv_anim_start(&out);
}

void otaProgressAnim(void *, int32_t value) {
  otaBarValue = value;
  lv_bar_set_value(otaBar, value, LV_ANIM_OFF);
}

void otaProgressReady(lv_anim_t *) {
  otaBarValue = otaBarTarget;
  lv_bar_set_value(otaBar, otaBarTarget, LV_ANIM_OFF);
}

lv_obj_t *centerLabel(lv_obj_t *parent, const lv_font_t *font, uint16_t color) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
  lv_obj_set_style_text_color(label, lv565(color), LV_PART_MAIN);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  return label;
}
}  // namespace

lv_obj_t *otaPageCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(page, 10, LV_PART_MAIN);
  otaPage = page;

  lv_obj_t *logo = centerLabel(page, &lv_font_press_start_40, NAME_ON);
  lv_obj_set_style_text_letter_space(logo, 0, LV_PART_MAIN);
  lv_label_set_text(logo, "YOY");

  otaTitle = centerLabel(page, &lv_font_noto_sc_14, FACE_IDLE);
  lv_obj_set_style_text_letter_space(otaTitle, 1, LV_PART_MAIN);
  lv_label_set_text(otaTitle, "");

  // 进度条宽度写死 180：跟着百分比数字宽度走会左右伸缩，页脚那次抖动的教训
  otaBar = lv_bar_create(page);
  lv_obj_set_size(otaBar, 180, 6);
  lv_obj_set_style_radius(otaBar, 3, LV_PART_MAIN);
  lv_obj_set_style_bg_color(otaBar, lv565(LED_OFF), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(otaBar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(otaBar, 3, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(otaBar, lv565(AMBER), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(otaBar, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_bar_set_range(otaBar, 0, 100);
  lv_bar_set_value(otaBar, 0, LV_ANIM_OFF);
  otaBarValue = 0;
  otaBarTarget = 0;

  otaPct = centerLabel(page, &lv_font_montserrat_12, FOOT_C);
  lv_label_set_text(otaPct, "0%");

  // 「别拔电」用琥珀不用红：升级是正常流程不是故障，红色留给真正的失败态
  otaWarn = centerLabel(page, &lv_font_noto_sc_12, AMBER);
  lv_obj_set_style_text_letter_space(otaWarn, 1, LV_PART_MAIN);
  lv_label_set_text(otaWarn, "\xE5\x88\xAB\xE6\x8B\x94\xE7\x94\xB5");  // 别拔电

  otaWhy = centerLabel(page, &lv_font_noto_sc_12, DANGER);
  lv_label_set_text(otaWhy, "");
  otaHint = centerLabel(page, &lv_font_noto_sc_12, FACE_IDLE);
  // 摆件可正常使用，等下一版
  lv_label_set_text(otaHint, "\xE6\x91\x86\xE4\xBB\xB6\xE5\x8F\xAF\xE6\xAD\xA3\xE5\xB8\xB8"
                             "\xE4\xBD\xBF\xE7\x94\xA8\xEF\xBC\x8C\xE7\xAD\x89\xE4\xB8\x8B"
                             "\xE4\xB8\x80\xE7\x89\x88");
  return page;
}

void otaPageUpdate() {
  if (!otaPage) return;
  bool failed = otaPhase() == OtaPhase::Failed;

  if (!applied) {
    applied = true;
    lastFailed = failed;
    otaApplyMode(failed);
  } else if (failed != lastFailed) {
    lastFailed = failed;
    otaTransition(failed);
  }

  if (failed) {
    lv_label_set_text(otaWhy, otaFailReason());
    return;
  }

  int percent = otaProgressPercent();
  if (percent == lastPercent) return;
  lastPercent = percent;
  otaBarTarget = percent;
  lv_anim_del(&otaBarValue, otaProgressAnim);
  if (otaBarValue == percent) {
    lv_bar_set_value(otaBar, percent, LV_ANIM_OFF);
  } else {
    lv_anim_t progress;
    lv_anim_init(&progress);
    lv_anim_set_var(&progress, &otaBarValue);
    lv_anim_set_exec_cb(&progress, otaProgressAnim);
    lv_anim_set_values(&progress, otaBarValue, percent);
    lv_anim_set_time(&progress, 160);
    lv_anim_set_path_cb(&progress, lv_anim_path_linear);
    lv_anim_set_ready_cb(&progress, otaProgressReady);
    lv_anim_start(&progress);
  }
  char text[8];
  snprintf(text, sizeof(text), "%d%%", percent);
  lv_label_set_text(otaPct, text);
}
