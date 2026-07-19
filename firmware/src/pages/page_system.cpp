#include "page_system.h"
#include "colors.h"
#include "components/led_bar.h"
#include "text_view_string.h"

static void fmtSpeedParts(float kbps, char *val, size_t vn, char *unit, size_t un) {
  if (kbps >= 1024.0f) { snprintf(val, vn, "%.1f", kbps / 1024.0f); snprintf(unit, un, "M/s"); }
  else                 { snprintf(val, vn, "%.0f", kbps);           snprintf(unit, un, "K/s"); }
}

struct StatW { lv_obj_t *num; lv_obj_t *bar; uint16_t sc; };

static lv_obj_t *sysPage    = nullptr;
static lv_obj_t *sysBody    = nullptr;
static lv_obj_t *sysDown    = nullptr;
static lv_obj_t *sysUp      = nullptr;
static lv_obj_t *sysBattFill= nullptr;
static lv_obj_t *sysPct     = nullptr;
static lv_obj_t *sysFoot    = nullptr;
static lv_obj_t *sysNoData  = nullptr;
static StatW     sysCpu = {}, sysMem = {};

static StatW sysBuildStat(lv_obj_t *parent, uint16_t sc, const char *label) {
  StatW st = {}; st.sc = sc;
  lv_obj_t *col = lv_obj_create(parent);
  lv_obj_remove_style_all(col);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_hor(col, 16, LV_PART_MAIN);
  lv_obj_set_style_pad_row(col, 4, LV_PART_MAIN);

  lv_obj_t *valRow = lv_obj_create(col);
  lv_obj_remove_style_all(valRow);
  lv_obj_clear_flag(valRow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(valRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(valRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(valRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(valRow, 1, LV_PART_MAIN);

  st.num = lv_label_create(valRow);
  lv_obj_set_style_text_font(st.num, &lv_font_montserrat_34, LV_PART_MAIN);
  lv_obj_set_style_text_color(st.num, lv565(sc), LV_PART_MAIN);
  lv_obj_set_style_shadow_width(st.num, 9, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(st.num, -2, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(st.num, lv565(sc), LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(st.num, LV_OPA_40, LV_PART_MAIN);
  lv_label_set_text(st.num, "0");

  lv_obj_t *pct = lv_label_create(valRow);
  lv_obj_set_style_text_font(pct, &lv_font_montserrat_14, LV_PART_MAIN);
  lv_obj_set_style_text_color(pct, lv565(sc), LV_PART_MAIN);
  lv_obj_set_style_text_opa(pct, LV_OPA_60, LV_PART_MAIN);
  lv_obj_set_style_pad_bottom(pct, 3, LV_PART_MAIN);
  lv_label_set_text(pct, "%");

  lv_obj_t *lbl = lv_label_create(col);
  lv_obj_set_style_text_font(lbl, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl, lv565(STAT_LABEL), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(lbl, 2, LV_PART_MAIN);
  lv_label_set_text(lbl, label);

  st.bar = ledBarCreate(col, 6, 7, 5, 2);
  return st;
}

lv_obj_t *systemCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  sysPage = page;

  sysBody = lv_obj_create(page);
  lv_obj_remove_style_all(sysBody);
  lv_obj_clear_flag(sysBody, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(sysBody, LV_PCT(100), LV_PCT(100));
  lv_obj_set_flex_flow(sysBody, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(sysBody, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(sysBody, 16, LV_PART_MAIN);

  lv_obj_t *stats = lv_obj_create(sysBody);
  lv_obj_remove_style_all(stats);
  lv_obj_clear_flag(stats, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(stats, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(stats, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(stats, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  sysCpu = sysBuildStat(stats, CPU_C, "CPU");
  lv_obj_t *divider = lv_obj_create(stats);
  lv_obj_remove_style_all(divider);
  lv_obj_set_size(divider, 1, 48);
  lv_obj_set_style_bg_color(divider, lv565(DIVIDER), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, LV_PART_MAIN);
  sysMem = sysBuildStat(stats, MEM_C, "\xE5\x86\x85\xE5\xAD\x98");

  lv_obj_t *sub = lv_obj_create(sysBody);
  lv_obj_remove_style_all(sub);
  lv_obj_clear_flag(sub, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(sub, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(sub, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(sub, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(sub, 9, LV_PART_MAIN);

  sysDown = lv_label_create(sub);
  lv_obj_set_style_text_font(sysDown, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysDown, lv565(SYS_SUB), LV_PART_MAIN);
  lv_label_set_recolor(sysDown, true);
  lv_label_set_text(sysDown, "");

  lv_obj_t *dot1 = lv_label_create(sub);
  lv_obj_set_style_text_font(dot1, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(dot1, lv565(SYS_DOT), LV_PART_MAIN);
  lv_label_set_text(dot1, "\xC2\xB7");

  sysUp = lv_label_create(sub);
  lv_obj_set_style_text_font(sysUp, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysUp, lv565(SYS_SUB), LV_PART_MAIN);
  lv_label_set_recolor(sysUp, true);
  lv_label_set_text(sysUp, "");

  lv_obj_t *dot2 = lv_label_create(sub);
  lv_obj_set_style_text_font(dot2, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(dot2, lv565(SYS_DOT), LV_PART_MAIN);
  lv_label_set_text(dot2, "\xC2\xB7");

  lv_obj_t *shell = lv_obj_create(sub);
  lv_obj_remove_style_all(shell);
  lv_obj_clear_flag(shell, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(shell, 22, 11);
  lv_obj_set_style_radius(shell, 2, LV_PART_MAIN);
  lv_obj_set_style_border_width(shell, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(shell, lv565(BATT_BD), LV_PART_MAIN);
  lv_obj_set_style_border_opa(shell, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_all(shell, 1, LV_PART_MAIN);
  lv_obj_add_flag(shell, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  sysBattFill = lv_obj_create(shell);
  lv_obj_remove_style_all(sysBattFill);
  lv_obj_set_style_height(sysBattFill, LV_PCT(100), LV_PART_MAIN);
  lv_obj_set_width(sysBattFill, 0);
  lv_obj_set_style_radius(sysBattFill, 1, LV_PART_MAIN);
  lv_obj_set_style_bg_color(sysBattFill, lv565(GOOD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(sysBattFill, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(sysBattFill, 4, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(sysBattFill, lv565(GOOD), LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(sysBattFill, LV_OPA_50, LV_PART_MAIN);
  lv_obj_align(sysBattFill, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *nub = lv_obj_create(shell);
  lv_obj_remove_style_all(nub);
  lv_obj_set_size(nub, 2, 5);
  lv_obj_set_style_bg_color(nub, lv565(BATT_BD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(nub, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_align(nub, LV_ALIGN_OUT_RIGHT_MID, 0, 0);

  sysPct = lv_label_create(sub);
  lv_obj_set_style_text_font(sysPct, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysPct, lv565(SYS_SUB_B), LV_PART_MAIN);
  lv_label_set_text(sysPct, "");

  sysFoot = lv_label_create(page);
  lv_obj_add_flag(sysFoot, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_style_text_font(sysFoot, &lv_font_montserrat_10, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysFoot, lv565(FOOT_TIME), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(sysFoot, 1, LV_PART_MAIN);
  lv_obj_align(sysFoot, LV_ALIGN_BOTTOM_MID, 0, -6);
  lv_label_set_text(sysFoot, "");

  sysNoData = lv_label_create(page);
  lv_obj_add_flag(sysNoData, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_style_text_font(sysNoData, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysNoData, lv565(FACE_IDLE), LV_PART_MAIN);
  lv_label_set_text(sysNoData, "NO SYSTEM DATA");
  lv_obj_center(sysNoData);
  lv_obj_add_flag(sysNoData, LV_OBJ_FLAG_HIDDEN);
  return page;
}

static void sysUpdateStat(StatW &st, int val) {
  if (!st.num) return;
  char num[8]; snprintf(num, sizeof(num), "%d", constrain(val, 0, 100));
  lv_label_set_text(st.num, num);
  int onN = (int)lround(constrain(val, 0, 100) / 100.0 * 6);
  ledBarUpdate(st.bar, onN, lv565(st.sc), false);
}

void systemUpdate(const SystemFrame &frame) {
  if (!sysPage) return;
  if (!frame.available) {
    lv_obj_add_flag(sysBody, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sysFoot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(sysNoData, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_clear_flag(sysBody, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(sysFoot, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(sysNoData, LV_OBJ_FLAG_HIDDEN);

  sysUpdateStat(sysCpu, frame.cpuPercent);
  sysUpdateStat(sysMem, frame.memoryPercent);

  char dv[12], du[8], uv[12], uu[8];
  fmtSpeedParts(frame.downloadKbps, dv, sizeof(dv), du, sizeof(du));
  fmtSpeedParts(frame.uploadKbps, uv, sizeof(uv), uu, sizeof(uu));
  lv_label_set_text(sysDown, (String("\xE2\x86\x93 #cfd8e6 ") + dv + "# " + du).c_str());
  lv_label_set_text(sysUp,   (String("\xE2\x86\x91 #cfd8e6 ") + uv + "# " + uu).c_str());

  int pct = frame.batteryPercent;
  pct = constrain(pct, 0, 100);
  lv_obj_set_width(sysBattFill, (lv_coord_t)lround(pct / 100.0 * 18));
  lv_label_set_text(sysPct, (String(pct) + "%").c_str());

  String foot = textString(frame.footerDate);
  String footTime = textString(frame.footerTime);
  if (foot.length() && footTime.length()) foot += "  ";
  foot += footTime;
  lv_label_set_text(sysFoot, foot.c_str());
  lv_obj_align(sysFoot, LV_ALIGN_BOTTOM_MID, 0, -6);
}

#if SYSTEM_DEMO
void systemDemo(lv_obj_t *parent) {
  systemCreate(parent);
  SystemFrame frame;
  frame.available = true; frame.cpuPercent = 42; frame.memoryPercent = 67;
  frame.downloadKbps = 1536; frame.uploadKbps = 256; frame.batteryPercent = 88;
  frame.footerDate = {"07-16 WED", 9}; frame.footerTime = {"14:32", 5};
  systemUpdate(frame);
}
#endif
