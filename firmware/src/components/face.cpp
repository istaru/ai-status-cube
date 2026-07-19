#include <esp_heap_caps.h>
#include "face.h"
#include "colors.h"

// canvas 内画实心圆
static void faceDot(lv_obj_t *cv, int cx, int cy, int r, lv_color_t col) {
  lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
  d.bg_color = col; d.bg_opa = LV_OPA_COVER; d.radius = LV_RADIUS_CIRCLE;
  lv_canvas_draw_rect(cv, cx - r, cy - r, 2 * r + 1, 2 * r + 1, &d);
}

// canvas 内画 1px 线段
static void faceLine(lv_obj_t *cv, int x1, int y1, int x2, int y2, lv_color_t col) {
  lv_point_t p[2] = {{(lv_coord_t)x1, (lv_coord_t)y1}, {(lv_coord_t)x2, (lv_coord_t)y2}};
  lv_draw_line_dsc_t d; lv_draw_line_dsc_init(&d);
  d.color = col; d.width = 1; d.opa = LV_OPA_COVER;
  lv_canvas_draw_line(cv, p, 2, &d);
}

// canvas 内画弧
static void faceArc(lv_obj_t *cv, int cx, int cy, int r, int start, int end, int w, lv_color_t col) {
  lv_draw_arc_dsc_t d; lv_draw_arc_dsc_init(&d);
  d.color = col; d.width = w; d.opa = LV_OPA_COVER;
  lv_canvas_draw_arc(cv, cx, cy, r, start, end, &d);
}

lv_obj_t *faceCreate(lv_obj_t *parent, int S) {
  lv_obj_t *cv = lv_canvas_create(parent);
  lv_obj_remove_style_all(cv);
  lv_obj_clear_flag(cv, LV_OBJ_FLAG_SCROLLABLE);
  size_t bufBytes = LV_CANVAS_BUF_SIZE_TRUE_COLOR_ALPHA(S, S);
  lv_color_t *buf = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM);
  if (!buf) buf = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf) return cv;
  lv_canvas_set_buffer(cv, buf, S, S, LV_IMG_CF_TRUE_COLOR_ALPHA);
  lv_obj_set_style_radius(cv, max(2, S / 8), LV_PART_MAIN);
  return cv;
}

void faceUpdate(lv_obj_t *cv, const char *mood, bool working, uint16_t brand, uint32_t idx) {
  if (!cv) return;
  lv_img_dsc_t *dsc = lv_canvas_get_img(cv);
  if (!dsc || !dsc->data) return;
  int S = dsc->header.w;
  String m(mood ? mood : "sleep");
  bool err = (m == "error");

  uint16_t fc     = err ? DANGER : (working ? brand : FACE_IDLE);
  uint16_t border = err ? DANGER : (working ? brand : FACE_BORDER);
  lv_color_t col = lv565(fc);

  // 1) 底
  lv_canvas_fill_bg(cv, lv_color_black(), LV_OPA_TRANSP);
  lv_draw_rect_dsc_t box; lv_draw_rect_dsc_init(&box);
  box.bg_color = lv565(FACE_BG); box.bg_opa = LV_OPA_COVER;
  box.radius = max(2, S / 8);
  box.border_width = working ? 2 : 1;
  box.border_color = lv565(border); box.border_opa = LV_OPA_COVER;
  lv_canvas_draw_rect(cv, 0, 0, S, S, &box);

  // 2) 特征
  int eyeR = max(1, S / 11);
  int elx = S * 32 / 100, erx = S * 68 / 100, ey = S * 40 / 100;
  int mcx = S / 2, my = S * 62 / 100, mr = max(2, S * 16 / 100);
  int arcW = max(1, S / 28);

  if (err) {
    for (int i = 0; i < 2; i++) {
      int ex = i ? erx : elx;
      faceLine(cv, ex - eyeR, ey - eyeR, ex + eyeR, ey + eyeR, col);
      faceLine(cv, ex - eyeR, ey + eyeR, ex + eyeR, ey - eyeR, col);
    }
    faceLine(cv, mcx - mr / 2, my, mcx - mr / 2 + mr, my, col);
  } else if (m == "sleep") {
    faceLine(cv, elx - eyeR, ey, elx + eyeR, ey, col);
    faceLine(cv, erx - eyeR, ey, erx + eyeR, ey, col);
    faceLine(cv, mcx - mr / 2, my, mcx - mr / 2 + mr, my, col);
  } else if (m == "sweat") {
    faceDot(cv, elx, ey, eyeR, col);
    faceDot(cv, erx, ey, eyeR, col);
    faceArc(cv, mcx, my + mr, mr, 180, 360, arcW, col);
    int dx = S * 84 / 100, dy = S * 22 / 100, dr = max(2, S * 9 / 100);
    faceDot(cv, dx, dy, dr, lv565(DROP));
    lv_point_t tri[3] = {{(lv_coord_t)(dx - dr), (lv_coord_t)dy},
                         {(lv_coord_t)(dx + dr), (lv_coord_t)dy},
                         {(lv_coord_t)dx, (lv_coord_t)(dy - dr * 2)}};
    lv_draw_rect_dsc_t td; lv_draw_rect_dsc_init(&td);
    td.bg_color = lv565(DROP); td.bg_opa = LV_OPA_COVER;
    lv_canvas_draw_polygon(cv, tri, 3, &td);
  } else {
    bool big = (idx % 4 == 3);
    faceDot(cv, elx, ey, eyeR, col);
    faceDot(cv, erx, ey, eyeR, col);
    if (big) {
      faceArc(cv, elx, ey, eyeR + 1, 0, 360, 1, col);
      faceArc(cv, erx, ey, eyeR + 1, 0, 360, 1, col);
    }
    faceArc(cv, mcx, my, mr, 0, 180, arcW, col);
    if (idx % 4 == 1) faceDot(cv, mcx, my + mr / 3, max(1, mr / 3), col);
  }

  // 3) 发光边框
  bool glow = working || err;
  lv_color_t gc = lv565(border);
  lv_obj_set_style_shadow_width(cv, glow ? max(6, S / 6) : 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(cv, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(cv, gc, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(cv, glow ? LV_OPA_60 : LV_OPA_TRANSP, LV_PART_MAIN);

  lv_obj_invalidate(cv);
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
