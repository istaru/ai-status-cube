#include <WiFi.h>
#include <TFT_eSPI.h>
#include <esp_heap_caps.h>
#include "lvgl_setup.h"
#include "colors.h"
#include "network.h"
#include "router.h"
#include "face.h"
#include "led_bar.h"
#include "overlays.h"
#include "boot.h"
#include "page_overview.h"
#include "page_clock.h"
#include "page_saver.h"
#include "page_system.h"
#include "page_chat.h"
#include "cnfont.h"

TFT_eSPI tft;
lv_obj_t *statusLabel = nullptr;

#define ANY_DEMO (LEDBAR_DEMO || FACE_DEMO || OVERVIEW_DEMO || CHAT_DEMO || \
                  SYSTEM_DEMO || CNFONT_DEMO || CLOCK_DEMO || SAVER_DEMO || OVERLAYS_DEMO)

// ---- 帧路由 · 失联页 · UI 组装（工单 11）----

static lv_obj_t *pageWrap[PG_COUNT] = {};
static lv_obj_t *waitWrap = nullptr;
static lv_obj_t *waitWhy  = nullptr;
static lv_obj_t *waitInfo = nullptr;
static PageId automaticPage = PG_OVERVIEW;
static int temporaryPage = PG_UNINIT;
int curPage = PG_UNINIT;

static PageId pageIdFor(const char *p) {
  String s(p ? p : "overview");
  if (s == "clock")  return PG_CLOCK;
  if (s == "system") return PG_SYSTEM;
  if (s == "chat")   return PG_CHAT;
  if (s == "saver")  return PG_SAVER;
  return PG_OVERVIEW;
}

static lv_obj_t *makePageWrap(lv_obj_t *scr) {
  lv_obj_t *w = lv_obj_create(scr);
  lv_obj_remove_style_all(w);
  lv_obj_set_size(w, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(w, LV_OBJ_FLAG_SCROLLABLE);
  return w;
}

lv_obj_t *waitingCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(page, 12, LV_PART_MAIN);

  lv_obj_t *logo = lv_label_create(page);
  lv_obj_set_style_text_font(logo, &lv_font_montserrat_48, LV_PART_MAIN);
  lv_obj_set_style_text_color(logo, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(logo, 4, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(logo, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_shadow_width(logo, 16, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(logo, LV_OPA_40, LV_PART_MAIN);
  lv_label_set_text(logo, "AI CUBE");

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

void waitingUpdate() {
  if (!waitWhy) return;
  const char *why = !WiFi.isConnected() ? "\xE8\xBF\x9E\xE6\x8E\xA5 WiFi"
                  : tcp.connected()     ? "\xE7\xAD\x89\xE5\xBE\x85\xE6\x95\xB0\xE6\x8D\xAE"
                                        : "\xE7\xAD\x89\xE5\xBE\x85 daemon";
  lv_label_set_text(waitWhy, why);
  int dots = (millis() / 500) % 4;
  String d; for (int i = 0; i < dots; i++) d += ".";
  String info = WiFi.isConnected() ? ("IP " + WiFi.localIP().toString() + " " + d)
                                   : ("WiFi " + d);
  lv_label_set_text(waitInfo, info.c_str());
}

void showPage(int which) {
  if (which == curPage) return;
  for (int i = 0; i < PG_COUNT; i++) {
    if (i == which) lv_obj_clear_flag(pageWrap[i], LV_OBJ_FLAG_HIDDEN);
    else            lv_obj_add_flag(pageWrap[i], LV_OBJ_FLAG_HIDDEN);
  }
  if (which == PG_WAIT) lv_obj_clear_flag(waitWrap, LV_OBJ_FLAG_HIDDEN);
  else                    lv_obj_add_flag(waitWrap, LV_OBJ_FLAG_HIDDEN);
  curPage = which;
}

void showTemporaryPage(PageId page) {
  temporaryPage = page;
  showPage(page);
}

void resumeAutomaticPage() {
  temporaryPage = PG_UNINIT;
  showPage(automaticPage);
}

bool automaticPageIsChat() {
  return automaticPage == PG_CHAT;
}

extern JsonDocument frame;
extern uint32_t animFrame;

void applyFrame() {
  animFrame++;
  const char *page      = frame["page"] | "overview";
  const char *dateCn    = frame["date"] | "";
  const char *dateAscii = frame["date_ascii"] | "";
  const char *tm        = frame["time"] | "";
  PageId pid = pageIdFor(page);
  automaticPage = pid;
  overviewUpdate(frame["tools"].as<JsonArrayConst>(), dateAscii, tm);
  clockUpdate(dateCn, dateAscii, tm, frame["weather"].as<JsonObjectConst>());
  systemUpdate(frame["system"].as<JsonObjectConst>(), dateAscii, tm);
  chatUpdate(frame["chat"].as<JsonObjectConst>(), dateAscii, tm);
  saverUpdate(tm);
  if (pid == PG_CHAT || temporaryPage == PG_UNINIT) showPage(pid);
  else                                               showPage(temporaryPage);
  overlaysUpdate(frame["alert"].as<JsonObjectConst>(), frame["brightness"] | 100);
}

void buildUi(lv_obj_t *scr) {
  pageWrap[PG_OVERVIEW] = makePageWrap(scr); overviewCreate(pageWrap[PG_OVERVIEW]);
  pageWrap[PG_CLOCK]    = makePageWrap(scr); clockCreate(pageWrap[PG_CLOCK]);
  pageWrap[PG_SYSTEM]   = makePageWrap(scr); systemCreate(pageWrap[PG_SYSTEM]);
  pageWrap[PG_CHAT]     = makePageWrap(scr); chatCreate(pageWrap[PG_CHAT]);
  pageWrap[PG_SAVER]    = makePageWrap(scr); saverCreate(pageWrap[PG_SAVER]);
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

  uint32_t bufPixels = tft.width() * 40;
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
#if SYSTEM_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); systemDemo(scr);
#endif
#if CNFONT_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); cnFontDemo(scr);
#endif
#if CLOCK_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN); clockDemo(scr);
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
                bufPixels, (unsigned)bufBytes, lvBufInPsram ? "PSRAM" : "INTERNAL",
                ESP.getFreeHeap(), ESP.getFreePsram());
}

void setStatus(const char *txt) {
  if (statusLabel) lv_label_set_text(statusLabel, txt);
}

void backlightInit() {
  ledcSetup(0, 5000, 8);
  ledcAttachPin(TFT_BL, 0);
  ledcWrite(0, 255);
}

void backlightSet(int pct) {
  pct = constrain(pct, 5, 100);
  ledcWrite(0, pct * 255 / 100);
}
