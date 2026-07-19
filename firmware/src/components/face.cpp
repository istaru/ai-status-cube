#include "face.h"
#include "colors.h"

// YOY 字母脸（A8）：帧内容与 docs/sim_cube_preview.html 的 MOOD_FRAMES /
// CHAT_FRAMES、sim_cube.py 的 ROBOT_FACES / CHAT_FACES 一一对应。
// 预览页用像素字体 Press Start 2P + CSS 动画；真机没有像素字体，用
// Montserrat 就近取档，动效按 animFrame 推帧近似（工作换帧 / 冒汗抖动 /
// 报错闪烁 / 睡眠变暗）。

// 预览页三档 .face 字号（62→22px / 36→13px / 25→10px，对话页 40→14px）就近取档
static const lv_font_t *faceFont(int S) {
  if (S >= 44) return &lv_font_montserrat_20;
  if (S >= 30) return &lv_font_montserrat_14;
  return &lv_font_montserrat_10;
}

lv_obj_t *faceCreate(lv_obj_t *parent, int S) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  // 汗珠要像预览页一样探出右上角一点，不能被自己裁掉
  lv_obj_add_flag(box, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_set_size(box, S, S);
  lv_obj_set_style_radius(box, max(2, S / 8), LV_PART_MAIN);
  lv_obj_set_style_bg_color(box, lv565(FACE_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(box, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(box, lv565(FACE_BORDER), LV_PART_MAIN);
  lv_obj_set_style_border_opa(box, LV_OPA_COVER, LV_PART_MAIN);

  lv_obj_t *lbl = lv_label_create(box);
  lv_obj_set_style_text_font(lbl, faceFont(S), LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl, lv565(FACE_IDLE), LV_PART_MAIN);
  lv_label_set_text(lbl, "yoy");
  lv_obj_center(lbl);

  // 冒汗档右上角的汗珠（预览页 .face::after 的 💧），平时隐藏
  lv_obj_t *drop = lv_obj_create(box);
  lv_obj_remove_style_all(drop);
  int dr = max(3, S / 7);
  lv_obj_set_size(drop, dr, dr);
  lv_obj_set_style_radius(drop, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_bg_color(drop, lv565(DROP), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(drop, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_align(drop, LV_ALIGN_TOP_RIGHT, dr / 3, -dr / 3);
  lv_obj_add_flag(drop, LV_OBJ_FLAG_HIDDEN);
  return box;
}

void faceUpdate(lv_obj_t *cv, const char *mood, bool working, uint16_t brand, uint32_t idx) {
  if (!cv) return;
  lv_obj_t *lbl  = lv_obj_get_child(cv, 0);
  lv_obj_t *drop = lv_obj_get_child(cv, 1);
  if (!lbl || !drop) return;
  String m(mood ? mood : "sleep");
  bool err   = (m == "error");
  bool sweat = (m == "sweat");

  // 帧集合与预览页 MOOD_FRAMES / CHAT_FRAMES 一致
  static const char *WORK[4]  = {"YOY", "YoY", "YOY", "YoY"};
  static const char *SPEAK[2] = {"YOY", "YoY"};
  const char *txt;
  if      (err)           txt = "YxY";
  else if (sweat)         txt = "Y0Y";
  else if (m == "sleep")  txt = "yoy";
  else if (m == "listen") txt = "Y\xE2\x80\xA2Y";  // 预览页是 Y·Y，字体无中点用 • 近似
  else if (m == "think")  txt = "Y~Y";
  else if (m == "speak")  txt = SPEAK[idx % 2];
  else                    txt = WORK[idx % 4];  // work / 未知 mood 一律按工作轮播
  lv_label_set_text(lbl, txt);

  // 冒汗、报错整脸变红（同预览页 --danger），工作用品牌色，睡眠暗淡
  uint16_t fc     = (err || sweat) ? DANGER : (working ? brand : FACE_IDLE);
  uint16_t border = (err || sweat) ? DANGER : (working ? brand : FACE_BORDER);
  lv_obj_set_style_text_color(lbl, lv565(fc), LV_PART_MAIN);
  lv_obj_set_style_border_color(cv, lv565(border), LV_PART_MAIN);
  lv_obj_set_style_border_width(cv, (working || err || sweat) ? 2 : 1, LV_PART_MAIN);

  // 预览页 CSS 动画的推帧近似：冒汗左右抖 1px；报错硬切闪烁；睡眠恒暗（打盹）。
  // 透明度设在字母标签上——LVGL v8 里父容器的 opa 不会层叠到子对象
  lv_obj_set_style_translate_x(cv, sweat ? ((idx & 1) ? 1 : -1) : 0, LV_PART_MAIN);
  lv_opa_t opa = LV_OPA_COVER;
  if (err && (idx & 1)) opa = LV_OPA_20;
  else if (m == "sleep") opa = LV_OPA_70;
  lv_obj_set_style_opa(lbl, opa, LV_PART_MAIN);

  if (sweat) lv_obj_clear_flag(drop, LV_OBJ_FLAG_HIDDEN);
  else       lv_obj_add_flag(drop, LV_OBJ_FLAG_HIDDEN);

  // 发光边框（工作/冒汗/报错）
  int S = lv_obj_get_style_width(cv, LV_PART_MAIN);
  bool glow = working || err || sweat;
  lv_obj_set_style_shadow_width(cv, glow ? max(6, S / 6) : 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(cv, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(cv, lv565(border), LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(cv, glow ? LV_OPA_60 : LV_OPA_TRANSP, LV_PART_MAIN);
}

#if FACE_DEMO
void faceDemo(lv_obj_t *parent) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, 12, LV_PART_MAIN);
  lv_obj_center(row);
  const char *moods[4] = {"work", "sleep", "sweat", "error"};
  for (int i = 0; i < 4; i++) {
    lv_obj_t *f = faceCreate(row, 48);
    faceUpdate(f, moods[i], /*working=*/i == 0, CLA, /*idx=*/3);
  }
}
#endif
