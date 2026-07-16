#include "page_overview.h"
#include "colors.h"
#include "face.h"
#include "led_bar.h"

struct OvTier {
  int face, namePx, modelPx, pctPx, badgePx;
  int nSeg, segW, segH, segGap;
  int pad, gap;
};
static const OvTier OV1 = {62, 20, 12, 14, 12, 10, 6, 13, 2, 10, 6};
static const OvTier OV2 = {36, 14, 10, 12, 10,  8, 5, 10, 2, 10, 6};
static const OvTier OV3 = {24, 12, 10, 10, 10,  5, 4,  7, 1,  6, 3};

static const lv_font_t *ovFont(int px) {
  if (px >= 20) return &lv_font_montserrat_20;
  if (px >= 14) return &lv_font_montserrat_14;
  if (px >= 12) return &lv_font_montserrat_12;
  return &lv_font_montserrat_10;
}

struct TileW {
  lv_obj_t *card, *face, *name, *model, *ctxRow, *bar, *pct, *badge;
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
  tw.name = lv_label_create(card);
  lv_obj_set_style_text_font(tw.name, ovFont(tp->namePx), LV_PART_MAIN);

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

  tw.badge = lv_label_create(card);
  lv_obj_add_flag(tw.badge, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_style_text_font(tw.badge, ovFont(tp->badgePx), LV_PART_MAIN);
  lv_obj_set_style_text_color(tw.badge, lv565(BADGE_C), LV_PART_MAIN);
  lv_obj_align(tw.badge, LV_ALIGN_TOP_RIGHT, -tp->pad + 1, tp->pad - 4);
  lv_obj_add_flag(tw.badge, LV_OBJ_FLAG_HIDDEN);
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

static void ovUpdateTile(TileW &tw, JsonObjectConst t, const OvTier *tp) {
  if (!tw.card) return;
  const char *id     = t["id"] | "?";
  const char *status = t["status"] | "idle";
  const char *model  = t["model"] | "";
  const char *mood   = t["mood"] | "sleep";
  int   ctx      = t["context_pct"] | 0;
  int   sessions = t["sessions"] | 1;
  bool  working  = String(status) == "working";
  bool  err      = String(mood) == "error";
  uint16_t brand = brandColor(id);

  if (working) {
    lv_obj_set_style_bg_color(tw.card, lv_color_mix(lv565(brand), lv565(SCREEN_BG), 51), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(tw.card, lv565(SCREEN_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(tw.card, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_width(tw.card, tp == &OV3 ? 1 : 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(tw.card, lv565(brand), LV_PART_MAIN);
    lv_obj_set_style_border_opa(tw.card, LV_OPA_70, LV_PART_MAIN);
  } else {
    lv_obj_set_style_bg_grad_dir(tw.card, LV_GRAD_DIR_NONE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(tw.card, lv565(TILE_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(tw.card, 0, LV_PART_MAIN);
  }

  faceUpdate(tw.face, mood, working, brand, animFrame);

  String name(id); name.toUpperCase();
  lv_label_set_text(tw.name, name.c_str());
  lv_obj_set_style_text_color(tw.name, lv565(working ? NAME_ON : NAME_IDLE), LV_PART_MAIN);

  lv_label_set_text(tw.model, model);
  lv_obj_set_style_text_color(tw.model, lv565(working ? MODEL_ON : MODEL_IDLE), LV_PART_MAIN);

  bool hot = ctx >= 80;
  int onN = (int)lround(ctx / 100.0 * tp->nSeg);
  ledBarUpdate(tw.bar, onN, lv565(brand), hot);
  lv_label_set_text(tw.pct, (String(ctx) + "%").c_str());
  lv_obj_set_style_text_color(tw.pct, lv565(hot ? DANGER : PCT_C), LV_PART_MAIN);

  if (sessions > 1) {
    lv_label_set_text(tw.badge, ("x" + String(sessions)).c_str());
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

  ovFootLbl = lv_label_create(parent);
  lv_obj_set_style_text_font(ovFootLbl, &lv_font_montserrat_10, LV_PART_MAIN);
  lv_obj_set_style_text_color(ovFootLbl, lv565(FOOT_C), LV_PART_MAIN);
  lv_obj_set_style_bg_color(ovFootLbl, lv565(FOOT_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ovFootLbl, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_hor(ovFootLbl, 8, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(ovFootLbl, 2, LV_PART_MAIN);
  lv_obj_set_style_radius(ovFootLbl, 3, LV_PART_MAIN);
  lv_obj_align(ovFootLbl, LV_ALIGN_BOTTOM_MID, 0, -5);
  lv_label_set_text(ovFootLbl, "");

  ovLastCount = -1;
  return page;
}

void overviewUpdate(JsonArrayConst tools, const char *footDate, const char *footTime) {
  if (!ovPage) return;
  int n = tools.size();
  if (n != ovLastCount) { overviewRebuild(n); ovLastCount = n; }
  const OvTier *tp = ovTierFor(n);
  int real = (n >= 4) ? 4 : n;
  for (int i = 0; i < real; i++)
    ovUpdateTile(ovTiles[i], tools[i], tp);

  String foot(footDate ? footDate : "");
  if (foot.length() && footTime && strlen(footTime)) foot += " \xC2\xB7 ";
  if (footTime) foot += footTime;
  lv_label_set_text(ovFootLbl, foot.c_str());
  lv_obj_align(ovFootLbl, LV_ALIGN_BOTTOM_MID, 0, -5);
}

#if OVERVIEW_DEMO
void overviewDemo(lv_obj_t *parent) {
  overviewCreate(parent);
  StaticJsonDocument<512> doc;
  JsonArray tools = doc.createNestedArray("tools");
  JsonObject a = tools.createNestedObject();
  a["id"] = "claude"; a["status"] = "working"; a["model"] = "sonnet-5";
  a["mood"] = "work"; a["context_pct"] = 62; a["sessions"] = 2;
  JsonObject b = tools.createNestedObject();
  b["id"] = "codex"; b["status"] = "idle"; b["model"] = "gpt-5.1-codex";
  b["mood"] = "sweat"; b["context_pct"] = 85; b["sessions"] = 1;
  JsonObject c = tools.createNestedObject();
  c["id"] = "grok"; c["status"] = "idle"; c["model"] = "grok-4";
  c["mood"] = "sleep"; c["context_pct"] = 20; c["sessions"] = 1;
  overviewUpdate(tools, "07-16 WED", "14:32");
}
#endif
