#include "page_overview.h"

#include <math.h>
#include <string>

#include "esp_heap_caps.h"

#include "colors.h"
#include "components/face.h"
#include "components/footer.h"
#include "components/led_bar.h"
#include "text_view_string.h"
#include "../fonts/custom_fonts.h"

struct OvTier {
  int face, namePx, modelPx, pctPx, badgePx;
  int nSeg, segW, segH, segGap;
  int pad, gap, nameGap;
};
static const OvTier OV1 = {62, 20, 12, 14, 12, 10, 6, 13, 2, 10, 6, 4};
static const OvTier OV2 = {36, 14, 10, 12, 10,  8, 5, 10, 2, 10, 6, 3};
static const OvTier OV3 = {24, 12, 10, 10, 10,  5, 4,  7, 1,  6, 3, 3};

static const lv_font_t *ovFont(int px) {
  if (px >= 20) return &lv_font_montserrat_20;
  if (px >= 14) return &lv_font_montserrat_14;
  if (px >= 12) return &lv_font_montserrat_12;
  return &lv_font_montserrat_10;
}

struct TileW {
  lv_obj_t *card, *face, *nameRow, *name, *model, *ctxRow, *bar, *pct, *badge;
};

static lv_obj_t   *ovPage    = nullptr;
static lv_obj_t   *ovFootLbl = nullptr;
static lv_obj_t   *ovEmpty   = nullptr;
static lv_obj_t   *ovNoAi    = nullptr;
static TileW       ovTiles[4] = {};
static int         ovLastCount = -1;
static lv_coord_t  ovCols[3], ovRows[3];

static const OvTier *ovTierFor(int n) { return n <= 1 ? &OV1 : (n == 2 ? &OV2 : &OV3); }

static void ovTracks(lv_coord_t *dsc, int n, int dim) {
  if (n == 1) { dsc[0] = dim; dsc[1] = LV_GRID_TEMPLATE_LAST; return; }
  dsc[0] = (dim - 1) / 2;
  dsc[1] = (dim - 1) - dsc[0];
  dsc[2] = LV_GRID_TEMPLATE_LAST;
}

static TileW ovBuildTile(lv_obj_t *page, const OvTier *tp, int col, int row, int cellW) {
  TileW tw = {};
  lv_obj_t *card = lv_obj_create(page);
  lv_obj_remove_style_all(card);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_grid_cell(card, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_STRETCH, row, 1);
  lv_obj_set_style_bg_color(card, lv565(TILE_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_all(card, tp->pad, LV_PART_MAIN);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(card, tp->gap, LV_PART_MAIN);
  tw.card = card;

  tw.face = faceCreate(card, tp->face);

  // 名字行：名字 + 会话数（x2）并排，会话数是名字的尾巴，不再是卡片右上角的角标。
  // LVGL 没有 baseline 对齐，用交叉轴底部对齐（END）再给会话数补一个 base_line
  // 差的下内边距把它顶上去，等效于基线对齐；会话数隐藏时 flex 会跳过它，
  // 名字自动回到卡片正中。
  tw.nameRow = lv_obj_create(card);
  lv_obj_remove_style_all(tw.nameRow);
  lv_obj_clear_flag(tw.nameRow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(tw.nameRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(tw.nameRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(tw.nameRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(tw.nameRow, tp->nameGap, LV_PART_MAIN);

  const lv_font_t *nameFont = ovFont(tp->namePx);
  tw.name = lv_label_create(tw.nameRow);
  lv_obj_set_style_text_font(tw.name, nameFont, LV_PART_MAIN);

  const lv_font_t *badgeFont = ovFont(tp->badgePx);
  tw.badge = lv_label_create(tw.nameRow);
  lv_obj_set_style_text_font(tw.badge, badgeFont, LV_PART_MAIN);
  int baseDelta = (int)nameFont->base_line - (int)badgeFont->base_line;
  if (baseDelta < 0) baseDelta = 0;
  lv_obj_set_style_pad_bottom(tw.badge, baseDelta, LV_PART_MAIN);
  lv_obj_add_flag(tw.badge, LV_OBJ_FLAG_HIDDEN);

  tw.model = lv_label_create(card);
  lv_obj_set_style_text_font(tw.model, ovFont(tp->modelPx), LV_PART_MAIN);
  lv_obj_set_width(tw.model, cellW - 2 * tp->pad);
  lv_label_set_long_mode(tw.model, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(tw.model, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

  tw.ctxRow = lv_obj_create(card);
  lv_obj_remove_style_all(tw.ctxRow);
  lv_obj_clear_flag(tw.ctxRow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(tw.ctxRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(tw.ctxRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(tw.ctxRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(tw.ctxRow, 6, LV_PART_MAIN);
  tw.bar = ledBarCreate(tw.ctxRow, tp->nSeg, tp->segW, tp->segH, tp->segGap);
  tw.pct = lv_label_create(tw.ctxRow);
  lv_obj_set_style_text_font(tw.pct, ovFont(tp->pctPx), LV_PART_MAIN);

  return tw;
}

static lv_obj_t *ovBuildEmpty(lv_obj_t *page, int col, int row, int cellW, int cellH) {
  lv_obj_t *cv = lv_canvas_create(page);
  lv_obj_remove_style_all(cv);
  lv_obj_set_grid_cell(cv, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_STRETCH, row, 1);
  size_t bytes = LV_CANVAS_BUF_SIZE_TRUE_COLOR(cellW, cellH);
  lv_color_t *buf = (lv_color_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  if (!buf) buf = (lv_color_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf) return cv;
  lv_canvas_set_buffer(cv, buf, cellW, cellH, LV_IMG_CF_TRUE_COLOR);
  lv_canvas_fill_bg(cv, lv565(TILE_BG), LV_OPA_COVER);
  lv_color_t hatch = lv565(C565(0x12, 0x14, 0x1a));
  for (int d = -cellH; d < cellW; d += 13) {
    lv_point_t p[2] = {{(lv_coord_t)d, (lv_coord_t)cellH}, {(lv_coord_t)(d + cellH), (lv_coord_t)0}};
    lv_draw_line_dsc_t dl; lv_draw_line_dsc_init(&dl);
    dl.color = hatch; dl.width = 1; dl.opa = LV_OPA_COVER;
    lv_canvas_draw_line(cv, p, 2, &dl);
  }
  return cv;
}

static void overviewRebuild(int n) {
  for (int i = 0; i < 4; i++) {
    if (ovTiles[i].card) lv_obj_del(ovTiles[i].card);
    ovTiles[i] = TileW{};
  }
  if (ovEmpty) { lv_obj_del(ovEmpty); ovEmpty = nullptr; }
  if (ovNoAi)  { lv_obj_del(ovNoAi);  ovNoAi  = nullptr; }

  int W = lv_obj_get_width(ovPage), H = lv_obj_get_height(ovPage);
  if (W <= 0) W = lv_disp_get_hor_res(nullptr);
  if (H <= 0) H = lv_disp_get_ver_res(nullptr);

  if (n <= 0) {
    lv_obj_set_layout(ovPage, 0);
    ovNoAi = lv_label_create(ovPage);
    lv_obj_set_style_text_font(ovNoAi, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(ovNoAi, lv565(FACE_IDLE), LV_PART_MAIN);
    lv_label_set_text(ovNoAi, "NO AI RUNNING");
    lv_obj_center(ovNoAi);
    return;
  }

  int cols = (n == 1) ? 1 : 2;
  int rows = (n <= 2) ? 1 : 2;
  ovTracks(ovCols, cols, W);
  ovTracks(ovRows, rows, H);
  lv_obj_set_grid_dsc_array(ovPage, ovCols, ovRows);
  lv_obj_set_layout(ovPage, LV_LAYOUT_GRID);

  const OvTier *tp = ovTierFor(n);
  int real = (n >= 4) ? 4 : n;
  for (int i = 0; i < real; i++) {
    int col = i % 2, row = i / 2;
    int cellW = ovCols[cols == 1 ? 0 : col];
    ovTiles[i] = ovBuildTile(ovPage, tp, col, row, cellW);
  }
  if (n == 3)
    ovEmpty = ovBuildEmpty(ovPage, 1, 1, ovCols[1], ovRows[1]);

  if (ovFootLbl) lv_obj_move_foreground(ovFootLbl);
}

extern uint32_t animFrame;

static void ovUpdateTile(TileW &tw, const ToolFrame &tool, const OvTier *tp) {
  if (!tw.card) return;
  std::string id = textString(tool.id);
  std::string model = textString(tool.model);
  std::string mood = textString(tool.mood);
  int ctx = tool.contextPercent;
  int sessions = tool.sessions;
  bool working = tool.working;
  bool err = mood == "error";
  uint16_t brand = brandColor(id.c_str());

  if (working) {
    // 纯色背景（品牌色 ~45% 混入底色），不用预览页早期的渐变：RGB565 画大面积
    // 暗色渐变只有约 30 个中间色，物理屏上必现横向色带；抖动只能把色带换成
    // 棋盘格（有序）或颗粒（误差扩散）纹理，三种都可见（2026-07-18 像素转储
    // 确认渲染无误后与用户确认的取舍）。预览页已同步改为纯色。
    lv_obj_set_style_bg_grad_dir(tw.card, LV_GRAD_DIR_NONE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(tw.card, lv_color_mix(lv565(brand), lv565(SCREEN_BG), 115), LV_PART_MAIN);
    lv_obj_set_style_border_width(tw.card, tp == &OV3 ? 1 : 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(tw.card, lv565(brand), LV_PART_MAIN);
    lv_obj_set_style_border_opa(tw.card, LV_OPA_70, LV_PART_MAIN);
  } else {
    lv_obj_set_style_bg_grad_dir(tw.card, LV_GRAD_DIR_NONE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(tw.card, lv565(TILE_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(tw.card, 0, LV_PART_MAIN);
  }

  faceUpdate(tw.face, mood.length() ? mood.c_str() : "sleep", working, brand, animFrame);

  std::string name = stringUpper(id);
  lv_label_set_text(tw.name, name.c_str());
  lv_obj_set_style_text_color(tw.name, lv565(working ? NAME_ON : NAME_IDLE), LV_PART_MAIN);

  lv_label_set_text(tw.model, model.c_str());
  lv_obj_set_style_text_color(tw.model, lv565(working ? MODEL_ON : MODEL_IDLE), LV_PART_MAIN);

  bool hot = ctx >= 80;
  int onN = (int)lround(ctx / 100.0 * tp->nSeg);
  ledBarUpdate(tw.bar, onN, lv565(brand), hot);
  lv_label_set_text(tw.pct, (std::to_string(ctx) + "%").c_str());
  lv_obj_set_style_text_color(tw.pct, lv565(hot ? DANGER : PCT_C), LV_PART_MAIN);

  if (sessions > 1) {
    lv_label_set_text(tw.badge, ("x" + std::to_string(sessions)).c_str());
    lv_obj_set_style_text_color(tw.badge, lv565(working ? MODEL_ON : BADGE_C), LV_PART_MAIN);
    lv_obj_clear_flag(tw.badge, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(tw.badge, LV_OBJ_FLAG_HIDDEN);
  }
}

lv_obj_t *overviewCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(GRID_SEP), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_all(page, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_row(page, 1, LV_PART_MAIN);
  lv_obj_set_style_pad_column(page, 1, LV_PART_MAIN);
  ovPage = page;

  ovFootLbl = footerCreate(parent);

  ovLastCount = -1;
  return page;
}

void overviewUpdate(const OverviewFrame &frame) {
  if (!ovPage) return;
  int n = frame.toolCount;
  if (n != ovLastCount) { overviewRebuild(n); ovLastCount = n; }
  const OvTier *tp = ovTierFor(n);
  int real = (n >= 4) ? 4 : n;
  for (int i = 0; i < real; i++)
    ovUpdateTile(ovTiles[i], frame.tools[i], tp);

  footerUpdate(ovFootLbl, frame.footer);
}

#if OVERVIEW_DEMO
void overviewDemo(lv_obj_t *parent) {
  overviewCreate(parent);
  OverviewFrame frame;
  frame.toolCount = 1;
  frame.tools[0] = {{"claude", 6}, {"sonnet-5", 8}, {"work", 4}, true, 62, 2};
  frame.footer = {{"2026-07-21 \xE5\x91\xA8\xE4\xBA\x8C", 17}, {"00:41:23", 8}};  // 周二
  overviewUpdate(frame);
}
#endif
