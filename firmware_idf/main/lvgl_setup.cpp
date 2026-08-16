#include <TFT_eSPI.h>
#include <esp_heap_caps.h>
#include <esp_arduino_version.h>
#include "lvgl_setup.h"
#include "colors.h"
#include "router.h"
#include "components/face.h"
#include "components/led_bar.h"
#include "components/overlays.h"
#include "components/boot.h"
#include "pages/page_overview.h"
#include "pages/page_saver.h"
#include "pages/page_chat.h"
#include "pages/page_ota.h"
#include "components/cnfont.h"
#include "components/status_header.h"
#include "components/weather_header.h"
#include "pages/page_chrome.h"

TFT_eSPI tft;
lv_obj_t *statusLabel = nullptr;

#define ANY_DEMO (LEDBAR_DEMO || FACE_DEMO || OVERVIEW_DEMO || CHAT_DEMO || \
                  CNFONT_DEMO || SAVER_DEMO || OVERLAYS_DEMO)

// ---- 帧路由 · 失联页 · UI 组装（工单 11）----

static lv_obj_t *pageWrap[PG_COUNT] = {};
static lv_obj_t *waitWrap = nullptr;
static lv_obj_t *waitWhy  = nullptr;
static lv_obj_t *waitInfo = nullptr;
PageId curPage = PG_UNINIT;

static lv_obj_t *makePageWrap(lv_obj_t *scr) {
  lv_obj_t *w = lv_obj_create(scr);
  lv_obj_remove_style_all(w);
  lv_obj_set_size(w, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(w, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_opa(w, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_add_flag(w, LV_OBJ_FLAG_HIDDEN);
  return w;
}

static void pageFadeOpa(void *var, int32_t v) {
  lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, LV_PART_MAIN);
}

static void pageFadeReady(lv_anim_t *a) {
  lv_obj_t *obj = (lv_obj_t *)a->var;
  if (lv_obj_get_style_opa(obj, LV_PART_MAIN) == LV_OPA_TRANSP)
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static void pageFade(lv_obj_t *obj, bool show) {
  if (!obj) return;
  lv_anim_del(obj, pageFadeOpa);
  if (!show && lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
  if (show && lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) {
    lv_obj_set_style_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
  lv_opa_t from = lv_obj_get_style_opa(obj, LV_PART_MAIN);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, pageFadeOpa);
  lv_anim_set_values(&a, from, show ? LV_OPA_COVER : LV_OPA_TRANSP);
  lv_anim_set_time(&a, 160);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  lv_anim_set_ready_cb(&a, pageFadeReady);
  lv_anim_start(&a);
}

lv_obj_t *waitingCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);  // 纯黑，见 colors.h
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(page, 12, LV_PART_MAIN);

  // 字标与开机页同一枚：工作态字母脸同款像素字，静态、纯白、无辉光、无方框。
  // press_start_40 下 "YOY" 就是 120×40，直接出图，不做 transform 缩放。
  lv_obj_t *logo = lv_label_create(page);
  lv_obj_set_style_text_font(logo, &lv_font_press_start_40, LV_PART_MAIN);
  lv_obj_set_style_text_color(logo, lv565(NAME_ON), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(logo, 0, LV_PART_MAIN);
  lv_label_set_text(logo, "YOY");

  waitWhy = lv_label_create(page);
  lv_obj_set_style_text_font(waitWhy, &lv_font_noto_sc_14, LV_PART_MAIN);
  lv_obj_set_style_text_color(waitWhy, lv565(FACE_IDLE), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(waitWhy, 1, LV_PART_MAIN);
  lv_label_set_text(waitWhy, "");

  waitInfo = lv_label_create(page);
  lv_obj_set_style_text_font(waitInfo, &lv_font_montserrat_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(waitInfo, lv565(NAME_ON), LV_PART_MAIN);
  lv_label_set_text(waitInfo, "");
  return page;
}

void waitingUpdate(const char *reason, const char *info) {
  if (!waitWhy) return;
  lv_label_set_text(waitWhy, reason ? reason : "");
  int dots = (millis() / 500) % 4;
  String d; for (int i = 0; i < dots; i++) d += ".";
  String detail = String(info ? info : "") + " " + d;
  lv_label_set_text(waitInfo, detail.c_str());
}

void showPage(PageId which) {
  if (which == curPage) return;
  for (int i = 0; i < PG_COUNT; i++) {
    pageFade(pageWrap[i], i == which);
  }
  pageFade(waitWrap, which == PG_WAIT);
  // 外框（天气页眉 / 系统状态栏）跟着页面走：对话页要满屏，见 pages/page_chrome.h
  bool chrome = pageShowsChrome(which);
  weatherHeaderSetVisible(chrome);
  statusHeaderSetVisible(chrome);
  curPage = which;
}

uint32_t animFrame = 0;

void buildUi(lv_obj_t *scr) {
  pageWrap[PG_OVERVIEW] = makePageWrap(scr); overviewCreate(pageWrap[PG_OVERVIEW]);
  pageWrap[PG_CHAT]     = makePageWrap(scr); chatCreate(pageWrap[PG_CHAT]);
  pageWrap[PG_SAVER]    = makePageWrap(scr); saverCreate(pageWrap[PG_SAVER]);
  pageWrap[PG_OTA]      = makePageWrap(scr); otaPageCreate(pageWrap[PG_OTA]);
  waitWrap = makePageWrap(scr); waitingCreate(waitWrap);
  overlaysCreate();
  if (statusLabel) lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);
  showPage(PG_WAIT);
}

// ---- LVGL flush 回调 ----
static void lvFlush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *px) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushColors((uint16_t *)px, w * h, true);
  tft.endWrite();
  lv_disp_flush_ready(drv);
}

void lvglInit() {
  lv_init();

  // 曾用 40 行分块缓冲（12.5% 屏）省内存，但总览页卡片的渐变背景一旦被切成
  // 多个缓冲块，每块会各自重新算一遍渐变，叠出重复的横向色阶条纹（2026-07-18
  // 实拍复现）。PSRAM 富余（约 8MB），改成整屏一块缓冲，渐变一次画完，
  // 彻底避免跨缓冲块的问题。
  uint32_t bufPixels = tft.width() * tft.height();
  size_t   bufBytes  = bufPixels * sizeof(lv_color_t);
  static lv_disp_draw_buf_t lvDrawBuf;
  static lv_disp_drv_t      lvDispDrv;
  static lv_color_t        *lvBuf1 = nullptr;
  lvBuf1 = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM);
  bool lvBufInPsram = (lvBuf1 != nullptr);
  if (!lvBuf1) lvBuf1 = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_disp_draw_buf_init(&lvDrawBuf, lvBuf1, nullptr, bufPixels);

  lv_disp_drv_init(&lvDispDrv);
  lvDispDrv.hor_res  = tft.width();
  lvDispDrv.ver_res  = tft.height();
  lvDispDrv.flush_cb = lvFlush;
  lvDispDrv.draw_buf = &lvDrawBuf;
  lv_disp_drv_register(&lvDispDrv);

  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x050608), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

  statusLabel = lv_label_create(scr);
  lv_obj_set_style_text_color(statusLabel, lv_color_hex(0x4b5262), LV_PART_MAIN);
  lv_label_set_text(statusLabel, "LVGL READY");
  lv_obj_center(statusLabel);

#if LEDBAR_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); ledBarDemo(scr);
#endif
#if FACE_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); faceDemo(scr);
#endif
#if OVERVIEW_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); overviewDemo(scr);
#endif
#if CHAT_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); chatDemo(scr);
#endif
#if CNFONT_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); cnFontDemo(scr);
#endif
#if SAVER_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); saverDemo(scr);
#endif
#if OVERLAYS_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);
  overlaysCreate();
  overlaysDemo();
#endif
  Serial.printf("[cnfont] noto_sc loaded: 12px lh=%d, 14px lh=%d\n",
                (int)lv_font_noto_sc_12.line_height, (int)lv_font_noto_sc_14.line_height);
  Serial.printf("[lvgl] draw buffer %u px (%u B) in %s; free heap=%u psram=%u\n",
                (unsigned)bufPixels, (unsigned)bufBytes, lvBufInPsram ? "PSRAM" : "INTERNAL",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
}

void setStatus(const char *txt) {
  if (statusLabel) lv_label_set_text(statusLabel, txt);
}

static int32_t currentBacklightPct = 100;

static void backlightWrite(int pct) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(TFT_BL, pct * 255 / 100);
#else
  ledcWrite(0, pct * 255 / 100);
#endif
}

static void backlightAnim(void *, int32_t v) {
  currentBacklightPct = v;
  backlightWrite(v);
}

void backlightInit() {
  currentBacklightPct = 100;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(TFT_BL, 5000, 8);
#else
  ledcSetup(0, 5000, 8);
  ledcAttachPin(TFT_BL, 0);
#endif
  backlightWrite(currentBacklightPct);
}

void backlightSet(int pct) {
  pct = constrain(pct, 5, 100);
  lv_anim_del(&currentBacklightPct, backlightAnim);
  if (currentBacklightPct == pct) return;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, &currentBacklightPct);
  lv_anim_set_exec_cb(&a, backlightAnim);
  lv_anim_set_values(&a, currentBacklightPct, pct);
  lv_anim_set_time(&a, 350);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  lv_anim_start(&a);
}
