#include "face.h"

#include <algorithm>
#include <string>
#include <string.h>

#include "colors.h"
#include "../fonts/custom_fonts.h"

// YOY 字母脸（A8）：帧内容、字体、动效都对齐 web/cube_preview.html——
// 字体用同款 Press Start 2P（src/fonts/lv_font_press_start_*.c），字母帧与
// 预览页 MOOD_FRAMES / CHAT_FRAMES 一一对应；
// 预览页的 CSS 动画在这里逐条翻译成 lv_anim：
//   工作 faceWork 呼吸缩放 + 轻摆 / 睡眠 faceSleep 打盹变暗 + 飘 z /
//   冒汗 faceSweat 0.3s 抖动 + drip 1.2s 汗珠滴落 / 报错 faceError 0.5s 硬切闪烁 /
//   佑伊 chatListen 1.5s 轻呼吸 / chatThink 1s 摇头 + 问号 / chatSpeak 0.8s 说话缩放。
// 字母帧轮播（YOY⇄YoY）由内部 550ms 定时器推进，同预览页节拍，
// 不再受 daemon 每秒一帧的推送节拍限制。

// ---- 每张脸的运行状态：faceUpdate 只登记，动效由定时器 + lv_anim 驱动 ----
struct FaceSlot {
  lv_obj_t *box, *lbl, *drop, *effectGlyph;  // box 为空；effectGlyph 显示 z / ?
  char mood[10];                // 页面状态 + 开机专用 rub/awake/smile
  char applied[10];             // 动画已按此 mood 配置，避免每帧重启
  bool working, appliedWorking;
  int slotIndex, zRise, zBaseZoom;
  lv_color_t visualFaceFrom, visualFaceTo, visualBorderFrom, visualBorderTo;
  lv_opa_t visualShadowFrom, visualShadowTo;
  uint16_t visualFaceTarget, visualBorderTarget;
  lv_opa_t visualShadowTarget;
  bool visualApplied;
};
// 总览 4 + 对话 1 + 开机 1，留点余量
static FaceSlot slots[8] = {};
static lv_timer_t *letterTimer = nullptr;
static uint32_t letterFrame = 0;

// 像素字体每个字符宽 = 字号，"YOY" 三个字符要装进 S 宽的方框
static const lv_font_t *faceFont(int S) {
  if (S >= 60) return &lv_font_press_start_20;
  if (S >= 44) return &lv_font_press_start_16;
  if (S >= 34) return &lv_font_press_start_12;
  return &lv_font_press_start_8;
}

static void animFaceVisual(void *var, int32_t v) {
  FaceSlot &s = *(FaceSlot *)var;
  uint8_t mix = (uint8_t)v;
  lv_color_t face = lv_color_mix(s.visualFaceTo, s.visualFaceFrom, mix);
  lv_color_t border = lv_color_mix(s.visualBorderTo, s.visualBorderFrom, mix);
  lv_opa_t shadow = (lv_opa_t)(s.visualShadowFrom +
      (s.visualShadowTo - s.visualShadowFrom) * v / 255);
  lv_obj_set_style_text_color(s.lbl, face, LV_PART_MAIN);
  lv_obj_set_style_border_color(s.box, border, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(s.box, border, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(s.box, shadow, LV_PART_MAIN);
}

static void animFaceVisualReady(lv_anim_t *a) {
  FaceSlot &s = *(FaceSlot *)a->var;
  lv_obj_set_style_text_color(s.lbl, s.visualFaceTo, LV_PART_MAIN);
  lv_obj_set_style_border_color(s.box, s.visualBorderTo, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(s.box, s.visualBorderTo, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(s.box, s.visualShadowTo, LV_PART_MAIN);
}

static const char *textFor(const char *mood, uint32_t frame) {
  static const char *WORK[4]  = {"YOY", "YoY", "YOY", "YoY"};
  static const char *SPEAK[2] = {"YOY", "YoY"};
  std::string m(mood);
  if (m == "error")  return "YxY";
  if (m == "sweat")  return "Y0Y";
  if (m == "sleep")  return "yoy";
  if (m == "rub")    return "y0y";
  if (m == "awake")  return "YOY";
  if (m == "smile")  return "YoY";
  if (m == "listen") return "Y\xC2\xB7Y";   // 与预览页同款 Y·Y
  if (m == "think")  return "Y~Y";
  if (m == "speak")  return SPEAK[frame % 2];
  return WORK[frame % 4];                   // work / 未知 mood 一律按工作轮播
}

// ---- lv_anim 胶水 ----
static void animZoom(void *var, int32_t v)  { lv_obj_set_style_transform_zoom((lv_obj_t *)var, v, LV_PART_MAIN); }
static void animAngle(void *var, int32_t v) { lv_obj_set_style_transform_angle((lv_obj_t *)var, v, LV_PART_MAIN); }
static void animTx(void *var, int32_t v)    { lv_obj_set_style_translate_x((lv_obj_t *)var, v, LV_PART_MAIN); }
static void animTy(void *var, int32_t v)    { lv_obj_set_style_translate_y((lv_obj_t *)var, v, LV_PART_MAIN); }
static void animOpa(void *var, int32_t v)   { lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, LV_PART_MAIN); }

static int32_t animCurrent(lv_obj_t *obj, lv_anim_exec_xcb_t cb) {
  if (cb == animZoom) return lv_obj_get_style_transform_zoom(obj, LV_PART_MAIN);
  if (cb == animAngle) return lv_obj_get_style_transform_angle(obj, LV_PART_MAIN);
  if (cb == animTx) return lv_obj_get_style_translate_x(obj, LV_PART_MAIN);
  if (cb == animTy) return lv_obj_get_style_translate_y(obj, LV_PART_MAIN);
  if (cb == animOpa) return lv_obj_get_style_opa(obj, LV_PART_MAIN);
  return 0;
}

// 睡眠 z 单向上飘，末尾透明后瞬间复位；slotIndex 负责让多张脸错开节拍。
static void animSleepZ(void *var, int32_t v) {
  FaceSlot &s = *(FaceSlot *)var;
  if (!s.effectGlyph) return;
  lv_obj_set_style_translate_y(s.effectGlyph, -(s.zRise * v / 1000), LV_PART_MAIN);
  lv_obj_set_style_transform_zoom(s.effectGlyph,
      s.zBaseZoom + (26 * v / 1000), LV_PART_MAIN);
  lv_opa_t opa = LV_OPA_COVER;
  if (v < 200) opa = (lv_opa_t)(LV_OPA_COVER * v / 200);
  else if (v > 800) opa = (lv_opa_t)(LV_OPA_COVER * (1000 - v) / 200);
  lv_obj_set_style_opa(s.effectGlyph, opa, LV_PART_MAIN);
}

// 往返循环动画：v0→v1 用 ms 毫秒，再原路返回，无限重复
static void animLoop(lv_obj_t *obj, lv_anim_exec_xcb_t cb, int32_t v0, int32_t v1,
                     uint32_t ms, lv_anim_path_cb_t path = lv_anim_path_ease_in_out,
                     bool fromCurrent = false, uint32_t delay = 0) {
  if (fromCurrent) v0 = animCurrent(obj, cb);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, cb);
  lv_anim_set_values(&a, v0, v1);
  lv_anim_set_time(&a, ms);
  lv_anim_set_playback_time(&a, ms);
  lv_anim_set_delay(&a, delay);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_path_cb(&a, path);
  lv_anim_start(&a);
}

static void animSettle(lv_obj_t *obj, lv_anim_exec_xcb_t cb, int32_t target,
                       uint32_t ms = 120) {
  int32_t current = animCurrent(obj, cb);
  if (current == target) return;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, cb);
  lv_anim_set_values(&a, current, target);
  lv_anim_set_time(&a, ms);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

static void animateFaceVisual(FaceSlot &s, uint16_t faceTarget,
                              uint16_t borderTarget, lv_opa_t shadowTarget) {
  if (s.visualApplied && s.visualFaceTarget == faceTarget &&
      s.visualBorderTarget == borderTarget && s.visualShadowTarget == shadowTarget) return;
  lv_anim_del(&s, animFaceVisual);
  s.visualFaceFrom = lv_obj_get_style_text_color(s.lbl, LV_PART_MAIN);
  s.visualFaceTo = lv565(faceTarget);
  s.visualBorderFrom = lv_obj_get_style_border_color(s.box, LV_PART_MAIN);
  s.visualBorderTo = lv565(borderTarget);
  s.visualShadowFrom = lv_obj_get_style_shadow_opa(s.box, LV_PART_MAIN);
  s.visualShadowTo = shadowTarget;
  s.visualFaceTarget = faceTarget;
  s.visualBorderTarget = borderTarget;
  s.visualShadowTarget = shadowTarget;
  s.visualApplied = true;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, &s);
  lv_anim_set_exec_cb(&a, animFaceVisual);
  lv_anim_set_values(&a, 0, 255);
  lv_anim_set_time(&a, 180);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_ready_cb(&a, animFaceVisualReady);
  lv_anim_start(&a);
}

static void animStop(FaceSlot &s, bool stopVisual = false) {
  if (stopVisual) lv_anim_del(&s, animFaceVisual);
  lv_anim_del(&s, animSleepZ);
  lv_anim_del(s.box, nullptr);
  lv_anim_del(s.lbl, nullptr);
  lv_anim_del(s.drop, nullptr);
  lv_anim_del(s.effectGlyph, nullptr);
}

static void animPrepare(FaceSlot &s, bool preserveBox) {
  animStop(s);
  // 新状态会从 box 当前的展示值继续；只有不再使用这些属性时才归零。
  if (!preserveBox) {
    lv_obj_set_style_transform_zoom(s.box, 256, LV_PART_MAIN);
    lv_obj_set_style_transform_angle(s.box, 0, LV_PART_MAIN);
    lv_obj_set_style_translate_x(s.box, 0, LV_PART_MAIN);
  }
  if (preserveBox) animSettle(s.lbl, animOpa, LV_OPA_COVER);
  else lv_obj_set_style_opa(s.lbl, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_translate_y(s.drop, 0, LV_PART_MAIN);
  lv_obj_set_style_opa(s.drop, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_transform_angle(s.effectGlyph, 0, LV_PART_MAIN);
  lv_obj_set_style_transform_zoom(s.effectGlyph, 256, LV_PART_MAIN);
  lv_obj_set_style_translate_y(s.effectGlyph, 0, LV_PART_MAIN);
  lv_obj_set_style_opa(s.effectGlyph, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_add_flag(s.effectGlyph, LV_OBJ_FLAG_HIDDEN);
}

// mood 或 working 变化时重配动画，参数逐条对应预览页的 @keyframes
static void animApply(FaceSlot &s) {
  std::string m(s.mood);
  bool preserveBox = m != "error" &&
                     (m == "sweat" || m == "sleep" || m == "listen" ||
                      m == "think" || m == "speak" || s.working);
  animPrepare(s, preserveBox);
  if (preserveBox) {
    bool usesZoom = m == "sleep" || m == "listen" || m == "speak" || s.working;
    bool usesAngle = m == "sweat" || m == "think" || s.working;
    bool usesTx = m == "sweat";
    if (!usesZoom) animSettle(s.box, animZoom, 256);
    if (!usesAngle) animSettle(s.box, animAngle, 0);
    if (!usesTx) animSettle(s.box, animTx, 0);
  }
  if (m == "sweat") {
    // faceSweat .3s 抖动（±1px 平移 + ±1° 微旋转）+ drip 1.2s 汗珠滴落
    animLoop(s.box, animTx, -1, 1, 150, lv_anim_path_linear, true);
    animLoop(s.box, animAngle, -10, 10, 150, lv_anim_path_linear, true);
    animLoop(s.drop, animTy, 0, 2, 600);
    animLoop(s.drop, animOpa, 140, 255, 600);
  } else if (m == "error") {
    // faceError .5s steps 硬切闪烁
    animLoop(s.lbl, animOpa, LV_OPA_COVER, LV_OPA_20, 250, lv_anim_path_step);
  } else if (m == "sleep") {
    // faceSleep 2.8s 打盹 + 2.4s 飘 z；所有尺寸显示，按槽位错开 300ms
    animLoop(s.box, animZoom, 256, 246, 1400,
             lv_anim_path_ease_in_out, true);
    animLoop(s.lbl, animOpa, LV_OPA_70, LV_OPA_50, 1400,
             lv_anim_path_ease_in_out, true);
    lv_label_set_text(s.effectGlyph, "z");
    lv_obj_set_style_text_color(s.effectGlyph, lv565(FACE_IDLE), LV_PART_MAIN);
    lv_obj_set_style_transform_zoom(s.effectGlyph, s.zBaseZoom, LV_PART_MAIN);
    lv_obj_set_style_opa(s.effectGlyph, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(s.effectGlyph, LV_OBJ_FLAG_HIDDEN);
    lv_anim_t z;
    lv_anim_init(&z);
    lv_anim_set_var(&z, &s);
    lv_anim_set_exec_cb(&z, animSleepZ);
    lv_anim_set_values(&z, 0, 1000);
    lv_anim_set_time(&z, 2400);
    lv_anim_set_delay(&z, (uint32_t)s.slotIndex * 300);
    lv_anim_set_repeat_count(&z, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&z, lv_anim_path_linear);
    lv_anim_start(&z);
  } else if (m == "listen") {
    // chatListen 1.5s 轻呼吸（缩到 0.95）
    animLoop(s.box, animZoom, 256, 243, 750,
             lv_anim_path_ease_in_out, true);
  } else if (m == "think") {
    // chatThink 1s 左右摇头（±3°）+ 右上角旋转问号（峰值约 1.1 倍）
    animLoop(s.box, animAngle, -30, 30, 500,
             lv_anim_path_ease_in_out, true);
    lv_label_set_text(s.effectGlyph, "?");
    lv_obj_set_style_text_color(s.effectGlyph, lv565(CHATC), LV_PART_MAIN);
    lv_obj_clear_flag(s.effectGlyph, LV_OBJ_FLAG_HIDDEN);
    animLoop(s.effectGlyph, animAngle, 0, 300, 500);
    animLoop(s.effectGlyph, animZoom, 256, 282, 500);
  } else if (m == "speak") {
    // chatSpeak .8s 说话缩放（1→1.1）
    animLoop(s.box, animZoom, 256, 282, 400,
             lv_anim_path_ease_in_out, true);
  } else if (s.working) {
    // faceWork 呼吸缩放（1→1.04）+ 克制的 ±1° 左右摆动
    animLoop(s.box, animZoom, 256, 266, 600,
             lv_anim_path_ease_in_out, true, (uint32_t)s.slotIndex * 60);
    animLoop(s.box, animAngle, -10, 10, 800,
             lv_anim_path_ease_in_out, true, (uint32_t)s.slotIndex * 60);
  }
}

// 550ms 字母帧节拍（同预览页 setInterval(tickAnimation, 550)）；
// 单帧 mood（睡眠等）文本不变就不动，免得空刷新
static void letterTick(lv_timer_t *) {
  letterFrame++;
  for (FaceSlot &s : slots)
    if (s.box) {
      const char *t = textFor(s.mood, letterFrame);
      if (strcmp(lv_label_get_text(s.lbl), t) != 0) lv_label_set_text(s.lbl, t);
    }
}

static void faceDelCb(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_target(e);
  for (FaceSlot &s : slots)
    if (s.box == obj) {
      // 先杀动画再放槽位，避免动画回调摸到已删除的对象
      animStop(s, true);
      s.box = nullptr;
    }
}

lv_obj_t *faceCreate(lv_obj_t *parent, int S) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  // 汗珠要像预览页一样探出右上角一点，不能被自己裁掉
  lv_obj_add_flag(box, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_set_size(box, S, S);
  lv_obj_set_style_radius(box, std::max(2, S / 8), LV_PART_MAIN);
  lv_obj_set_style_bg_color(box, lv565(FACE_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(box, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(box, lv565(FACE_BORDER), LV_PART_MAIN);
  lv_obj_set_style_border_opa(box, LV_OPA_COVER, LV_PART_MAIN);
  // 缩放/旋转动画都围着中心转
  lv_obj_set_style_transform_pivot_x(box, LV_PCT(50), LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_y(box, LV_PCT(50), LV_PART_MAIN);

  lv_obj_t *lbl = lv_label_create(box);
  lv_obj_set_style_text_font(lbl, faceFont(S), LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl, lv565(FACE_IDLE), LV_PART_MAIN);
  lv_label_set_text(lbl, "yoy");
  lv_obj_center(lbl);

  // 冒汗档右上角的汗珠（预览页 .face::after 的 💧），平时隐藏
  lv_obj_t *drop = lv_obj_create(box);
  lv_obj_remove_style_all(drop);
  int dr = std::max(3, S / 7);
  lv_obj_set_size(drop, dr, dr);
  lv_obj_set_style_radius(drop, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_bg_color(drop, lv565(DROP), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(drop, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_align(drop, LV_ALIGN_TOP_RIGHT, dr / 3, -dr / 3);
  lv_obj_add_flag(drop, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t *effectGlyph = lv_label_create(box);
  lv_obj_set_style_text_font(effectGlyph, &lv_font_montserrat_10, LV_PART_MAIN);
  lv_obj_set_style_text_color(effectGlyph, lv565(FACE_IDLE), LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_x(effectGlyph, LV_PCT(50), LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_y(effectGlyph, LV_PCT(50), LV_PART_MAIN);
  lv_label_set_text(effectGlyph, "");
  lv_obj_align(effectGlyph, LV_ALIGN_TOP_RIGHT, std::max(2, S / 12), -std::max(2, S / 12));
  lv_obj_add_flag(effectGlyph, LV_OBJ_FLAG_HIDDEN);

  for (int i = 0; i < (int)(sizeof(slots) / sizeof(slots[0])); i++) {
    FaceSlot &s = slots[i];
    if (!s.box) {
      s = FaceSlot{};
      s.box = box; s.lbl = lbl; s.drop = drop; s.effectGlyph = effectGlyph;
      s.slotIndex = i;
      s.zRise = S >= 44 ? 10 : (S >= 34 ? 7 : 5);
      s.zBaseZoom = S >= 44 ? 307 : (S >= 34 ? 205 : 154);  // 10px 字体约取 12/8/6px
      strcpy(s.mood, "sleep");
      break;
    }
  }
  lv_obj_add_event_cb(box, faceDelCb, LV_EVENT_DELETE, nullptr);
  if (!letterTimer) letterTimer = lv_timer_create(letterTick, 550, nullptr);
  return box;
}

void faceUpdate(lv_obj_t *cv, const char *mood, bool working, uint16_t brand, uint32_t idx) {
  (void)idx;  // 字母帧改由内部 550ms 定时器推进，不再跟 daemon 推送节拍
  if (!cv) return;
  FaceSlot *sp = nullptr;
  for (FaceSlot &s : slots)
    if (s.box == cv) { sp = &s; break; }
  if (!sp) return;
  FaceSlot &s = *sp;

  snprintf(s.mood, sizeof(s.mood), "%s", mood ? mood : "sleep");
  s.working = working;
  std::string m(s.mood);
  bool err   = (m == "error");
  bool sweat = (m == "sweat");

  lv_label_set_text(s.lbl, textFor(s.mood, letterFrame));

  // 冒汗、报错整脸变红（同预览页 --danger），工作用品牌色，睡眠暗淡
  uint16_t fc     = (err || sweat) ? DANGER : (working ? brand : FACE_IDLE);
  uint16_t border = (err || sweat) ? DANGER : (working ? brand : FACE_BORDER);
  lv_obj_set_style_border_width(cv, (working || err || sweat) ? 2 : 1, LV_PART_MAIN);

  if (sweat) lv_obj_clear_flag(s.drop, LV_OBJ_FLAG_HIDDEN);
  else       lv_obj_add_flag(s.drop, LV_OBJ_FLAG_HIDDEN);

  // 发光边框（工作/冒汗/报错）
  int S = lv_obj_get_style_width(cv, LV_PART_MAIN);
  bool glow = working || err || sweat;
  lv_obj_set_style_shadow_width(cv, glow ? std::max(6, S / 6) : 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(cv, 0, LV_PART_MAIN);

  // mood / working 变了才重配动画，别每帧从头播
  if (m != s.applied || working != s.appliedWorking) {
    animApply(s);
    snprintf(s.applied, sizeof(s.applied), "%s", s.mood);
    s.appliedWorking = working;
  }
  animateFaceVisual(s, fc, border, glow ? LV_OPA_60 : LV_OPA_TRANSP);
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
    faceUpdate(f, moods[i], /*working=*/i == 0, CLA, /*idx=*/0);
  }
}
#endif
