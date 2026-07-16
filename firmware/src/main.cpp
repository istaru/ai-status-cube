// AI 状态摆件 · 最小验证固件
//
// 目标：硬件到手当天就能刷进去看效果（PLAN.md 阶段三第 1/3/4/5 步的最小集）。
// 流程：开机动画(A11) → 连 WiFi（硬编码，见 secrets.h）→ 监听 UDP :8464
// 发现 daemon → TCP :8462 收每秒一行的 JSON 状态帧 → 按 page 字段渲染。
//
// UI 基准：docs/sim_cube_preview.html（320×240 像素屏预览，已确认为真机显示基准）。
// 本固件按该预览一比一还原布局/配色/LED 分段条/发光边框/数码钟/电量图标；
// 受内置字库所限的两类元素按「绘图近似」处理：
// - 表情脸（•‿• / ◕‿◕ / •⌓• / -_- / >_< 等）用圆点+弧线绘制仿真，
//   与 sim_cube.py 的 ROBOT_FACES / daemon 的 mood 语义一一对应；
// - 中文字段（城市/天气/内存/小智/横幅文案等）暂以英文或数字近似（无 CJK 字库，
//   需 vlw 中文字库另行排期）；日期用 daemon 额外提供的 ASCII 字段 date_ascii。

#include <WiFi.h>
#include <WiFiUdp.h>
#include <TFT_eSPI.h>
#include <ArduinoJson.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include "secrets.h"

// ---- 协议常量（与 daemon/aicube_daemon/config.py 保持一致）----
static const uint16_t UDP_BEACON_PORT = 8464;
static const char    *UDP_BEACON_MAGIC = "AICUBE1";
static const uint32_t LINK_TIMEOUT_MS = 30 * 1000;  // 断流 30 秒 → 失联画面（A5）

TFT_eSPI tft;
TFT_eSprite spr(&tft);
bool useSprite = false;          // 全屏 sprite 需要 PSRAM，失败则直绘
TFT_eSPI *gfx = &tft;            // 统一画布指针（TFT_eSprite 继承 TFT_eSPI）

WiFiUDP udp;
WiFiClient tcp;
JsonDocument frame;              // 最近一帧状态
bool hasFrame = false;
uint32_t lastFrameMs = 0;
String lineBuf;
uint32_t animFrame = 0;          // 动画帧计数：每收到一帧 +1，驱动表情轮播

// ========================================================================
// LVGL 显示驱动（工单 01 · 地基）
// 让 LVGL 从「已引入未使用」变成「真正接管屏幕」。本票只搭地基：注册显示
// 驱动 + flush_cb + 深色根屏 + 占位标签；下方旧的立即模式页面函数
// （drawTile/pageClock/... ）暂时保留，作为后续页面票照抄尺寸/配色/分档的
// 参照，运行时不再被调用（屏幕所有权已交给 LVGL）。
// ========================================================================
static lv_disp_draw_buf_t lvDrawBuf;
static lv_disp_drv_t      lvDispDrv;
static lv_color_t        *lvBuf1 = nullptr;
static const uint32_t     LV_DRAW_LINES = 40;      // 部分刷新缓冲：屏宽 × 40 行
static bool               lvBufInPsram  = false;
lv_obj_t                 *statusLabel   = nullptr; // 页面票落地前的临时可视状态占位

void lvglInit();
void setStatus(const char *txt);

// ========================================================================
// 调色板：全部取自 docs/sim_cube_preview.html 的 CSS 变量，转成 RGB565
// ========================================================================
#define C565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// 品牌色（--claude/--codex/--gemini/--grok）
static const uint16_t CLA = C565(0xff, 0x8a, 0x5c);
static const uint16_t COD = C565(0x2f, 0xe3, 0xa8);
static const uint16_t GEM = C565(0x6c, 0x9e, 0xff);
static const uint16_t GRK = C565(0xc3, 0xcd, 0xda);
// 语义色
static const uint16_t DANGER = C565(0xff, 0x4d, 0x5e);
static const uint16_t GOOD   = C565(0x33, 0xe0, 0x7a);
static const uint16_t AMBER  = C565(0xff, 0xb4, 0x54);
static const uint16_t CHATC  = C565(0x7f, 0xd4, 0xff);
static const uint16_t DROP   = C565(0x7f, 0xd4, 0xff);   // 汗珠（蓝）

// 屏幕/总览页
static const uint16_t SCREEN_BG  = C565(0x05, 0x06, 0x08);
static const uint16_t TILE_BG    = C565(0x05, 0x06, 0x08);
static const uint16_t GRID_SEP   = C565(0x1c, 0x20, 0x28);  // 田字格 1px 分隔线
static const uint16_t FACE_BG    = C565(0x0e, 0x11, 0x18);
static const uint16_t FACE_BORDER= C565(0x22, 0x26, 0x30);
static const uint16_t FACE_IDLE  = C565(0x4b, 0x52, 0x62);
static const uint16_t NAME_IDLE  = C565(0x7d, 0x85, 0x94);
static const uint16_t NAME_ON    = C565(0xf2, 0xf4, 0xf8);
static const uint16_t MODEL_IDLE = C565(0x4c, 0x53, 0x61);
static const uint16_t MODEL_ON   = C565(0x88, 0x91, 0xa1);
static const uint16_t PCT_C      = C565(0x88, 0x91, 0xa1);
static const uint16_t BADGE_C    = C565(0x54, 0x5b, 0x6b);
static const uint16_t LED_OFF    = C565(0x17, 0x1c, 0x26);
static const uint16_t FOOT_C     = C565(0xae, 0xb6, 0xc4);
static const uint16_t FOOT_BG    = C565(0x0b, 0x0d, 0x12);
static const uint16_t TEXT_C     = C565(0xcf, 0xd8, 0xe6);
// 时钟页
static const uint16_t CLK_DATE   = C565(0x6b, 0x72, 0x80);
static const uint16_t CLK_WX     = C565(0x90, 0x96, 0xa3);
static const uint16_t CLK_WX_B   = C565(0xcf, 0xd8, 0xe6);
// 系统页
static const uint16_t CPU_C      = C565(0x7f, 0xa8, 0xff);
static const uint16_t MEM_C      = C565(0xb0, 0x9c, 0xf5);
static const uint16_t STAT_LABEL = C565(0x6b, 0x72, 0x80);
static const uint16_t SYS_SUB    = C565(0x88, 0x91, 0xa1);
static const uint16_t SYS_SUB_B  = C565(0xcf, 0xd8, 0xe6);
static const uint16_t SYS_DOT    = C565(0x3a, 0x41, 0x50);
static const uint16_t BATT_BD    = C565(0x4b, 0x52, 0x66);
static const uint16_t DIVIDER    = C565(0x20, 0x24, 0x2c);
static const uint16_t FOOT_TIME  = C565(0x45, 0x4b, 0x58);
// 屏保页
static const uint16_t SAVER_STAR = C565(0x3a, 0x41, 0x50);
static const uint16_t SAVER_BOT  = C565(0x4b, 0x52, 0x62);
static const uint16_t SAVER_TIME = C565(0x56, 0x5e, 0x6e);
// 聊天页
static const uint16_t CHAT_NAME  = C565(0xf2, 0xf4, 0xf8);
static const uint16_t CHAT_STATE = C565(0x88, 0x91, 0xa1);

uint16_t brandColor(const char *id) {
  String s(id ? id : "");
  if (s == "claude") return CLA;
  if (s == "codex")  return COD;
  if (s == "gemini") return GEM;
  if (s == "grok")   return GRK;
  return GRK;
}

// ---- 背光 PWM（A7：daemon 推 brightness%，映射 BLK 引脚）----
void backlightInit() {
  ledcSetup(0, 5000, 8);
  ledcAttachPin(TFT_BL, 0);
  ledcWrite(0, 255);
}
void backlightSet(int pct) {
  pct = constrain(pct, 5, 100);  // 底线 5%，避免误推 0 变黑屏
  ledcWrite(0, pct * 255 / 100);
}

// ---- 画布收尾 ----
void flush() {
  if (useSprite) spr.pushSprite(0, 0);
}
void clearCanvas(uint16_t color = SCREEN_BG) {
  if (useSprite) spr.fillSprite(color);
  else tft.fillScreen(color);
}

// ========================================================================
// 绘制基元：表情脸 + LED 分段条（与预览 .face / .led-bar 一一对应）
// ========================================================================

// 表情脸：在圆角方框内用圆点/弧线仿真 •‿• / -_- / •⌓• / >_< 等。
// mood: "work" / "sleep" / "sweat" / "error"。fc=脸部主色，working 时挂品牌色边框。
void drawFaceBox(TFT_eSPI *g, int bx, int by, int S, const char *mood,
                 uint16_t fc, uint16_t border, bool working, uint32_t idx) {
  int r = max(2, S / 8);
  g->fillRoundRect(bx, by, S, S, r, FACE_BG);
  g->drawRoundRect(bx, by, S, S, r, border);
  if (working) g->drawRoundRect(bx + 1, by + 1, S - 2, S - 2, max(1, r - 1), border);

  int eyeR = max(1, S / 11);
  int elx = bx + S * 32 / 100, erx = bx + S * 68 / 100, ey = by + S * 40 / 100;
  int mcx = bx + S / 2, my = by + S * 62 / 100, mr = max(2, S * 16 / 100);
  String m(mood ? mood : "sleep");

  if (m == "error") {           // >_< / ×_×：X 眼 + 扁嘴，全红
    for (int i = 0; i < 2; i++) {
      int ex = i ? erx : elx;
      g->drawLine(ex - eyeR, ey - eyeR, ex + eyeR, ey + eyeR, DANGER);
      g->drawLine(ex - eyeR, ey + eyeR, ex + eyeR, ey - eyeR, DANGER);
    }
    g->drawFastHLine(mcx - mr / 2, my, mr, DANGER);
  } else if (m == "sleep") {    // -_-：闭眼两横 + 扁嘴
    g->drawFastHLine(elx - eyeR, ey, 2 * eyeR + 1, fc);
    g->drawFastHLine(erx - eyeR, ey, 2 * eyeR + 1, fc);
    g->drawFastHLine(mcx - mr / 2, my, mr, fc);
  } else if (m == "sweat") {    // •⌓•：圆眼 + 上弧嘴 + 右上角汗珠
    g->fillCircle(elx, ey, eyeR, fc);
    g->fillCircle(erx, ey, eyeR, fc);
    g->drawCircleHelper(mcx, my + mr, mr, 0x1 | 0x2, fc);   // ⌓ 上半弧
    int dx = bx + S * 84 / 100, dy = by + S * 22 / 100, dr = max(2, S * 9 / 100);
    g->fillCircle(dx, dy, dr, DROP);
    g->fillTriangle(dx - dr, dy, dx + dr, dy, dx, dy - dr * 2, DROP);
  } else {                       // work：圆眼 + 下弧笑嘴（第 4 帧睁大眼 ◕，第 2 帧张嘴 ▿）
    bool big = (idx % 4 == 3);
    g->fillCircle(elx, ey, eyeR, fc);
    g->fillCircle(erx, ey, eyeR, fc);
    if (big) { g->drawCircle(elx, ey, eyeR + 1, fc); g->drawCircle(erx, ey, eyeR + 1, fc); }
    g->drawCircleHelper(mcx, my, mr, 0x4 | 0x8, fc);        // ‿ 下半弧
    g->drawCircleHelper(mcx, my, max(1, mr - 1), 0x4 | 0x8, fc);
    if (idx % 4 == 1) g->fillCircle(mcx, my + mr / 3, max(1, mr / 3), fc);  // ▿ 张嘴
  }
}

// LED 分段条：nSeg 段，onN 段点亮。返回总宽度。hot=≥80% 时整条变红。
int drawLedBar(TFT_eSPI *g, int x, int y, int segW, int segH, int gap,
               int nSeg, int onN, uint16_t onColor, bool hot) {
  uint16_t oc = hot ? DANGER : onColor;
  for (int i = 0; i < nSeg; i++) {
    int xi = x + i * (segW + gap);
    g->fillRect(xi, y, segW, segH, i < onN ? oc : LED_OFF);
  }
  return nSeg * (segW + gap) - gap;
}

// ========================================================================
// LVGL 共用组件：LED 分段条（工单 02 · 对应预览 .led-bar / .stat-bar）
// 一排 lv_obj 小方块 + flex 行容器，与预览的 `.led-bar i` 一一对应。
// 供总览页（04）上下文条、系统页（07）CPU/MEM 条复用：
//   lv_obj_t *bar = ledBarCreate(parent, nSeg, segW, segH, gap);  // 建树一次
//   ledBarUpdate(bar, onN, onColor, hot);                          // 收帧只更新
// hot（上下文/占用 ≥80%）时整条点亮段变红 DANGER，与 drawLedBar 逻辑一致。
// ========================================================================

// 把已有的 RGB565 uint16 调色板常量转成 lv_color_t（16 位色 + LV_COLOR_16_SWAP=0，
// 内存里就是原生 RGB565，直接塞 .full 即可；字节交换在 lvFlush 侧做）。
static inline lv_color_t lv565(uint16_t v) { lv_color_t c; c.full = v; return c; }

static const uint16_t LED_BORDER = C565(0x22, 0x28, 0x33);  // 灭段细边框（近似预览 .led-bar i 边框）

// 建一条 nSeg 段的 LED 条：透明 flex 行容器 + nSeg 个小方块，初始全灭。
lv_obj_t *ledBarCreate(lv_obj_t *parent, int nSeg, int segW, int segH, int gap) {
  lv_obj_t *bar = lv_obj_create(parent);
  lv_obj_remove_style_all(bar);                       // 去掉默认背景/边框/内边距
  lv_obj_set_size(bar, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(bar, gap, LV_PART_MAIN);  // 段间距（预览 gap:2px）

  for (int i = 0; i < nSeg; i++) {
    lv_obj_t *seg = lv_obj_create(bar);
    lv_obj_remove_style_all(seg);
    lv_obj_set_size(seg, segW, segH);
    lv_obj_clear_flag(seg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(seg, 1, LV_PART_MAIN);       // 预览 border-radius:1px
    lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(seg, lv565(LED_OFF), LV_PART_MAIN);
    lv_obj_set_style_border_width(seg, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(seg, lv565(LED_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_opa(seg, LV_OPA_60, LV_PART_MAIN);
  }
  return bar;
}

// 刷新一条 LED 条：前 onN 段点亮为 onColor（hot 时统一 DANGER）+ 轻微发光，其余灭。
void ledBarUpdate(lv_obj_t *bar, int onN, lv_color_t onColor, bool hot) {
  if (!bar) return;
  lv_color_t oc = hot ? lv565(DANGER) : onColor;
  uint32_t n = lv_obj_get_child_cnt(bar);
  for (uint32_t i = 0; i < n; i++) {
    lv_obj_t *seg = lv_obj_get_child(bar, i);
    bool on = (int)i < onN;
    lv_obj_set_style_bg_color(seg, on ? oc : lv565(LED_OFF), LV_PART_MAIN);
    // 点亮段近似预览 box-shadow:0 0 4px rgba(rc,.5) 的发光
    lv_obj_set_style_shadow_width(seg, on ? 4 : 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_spread(seg, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(seg, oc, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(seg, on ? LV_OPA_50 : LV_OPA_TRANSP, LV_PART_MAIN);
  }
}

// 验收演示（默认关）：把 LEDBAR_DEMO 置 1 重刷，即可在真机屏上看到
// 一条 6 段、点亮 4 段、hot 变红的条（对应 CLA 品牌色被 hot 覆盖成 DANGER）。
#ifndef LEDBAR_DEMO
#define LEDBAR_DEMO 0
#endif
#if LEDBAR_DEMO
void ledBarDemo(lv_obj_t *parent) {
  lv_obj_t *bar = ledBarCreate(parent, 6, 6, 13, 2);  // TS1 档尺寸
  lv_obj_center(bar);
  ledBarUpdate(bar, 4, lv565(CLA), /*hot=*/true);
}
#endif

// ========================================================================
// LVGL 共用组件：表情脸（工单 03 · 对应预览 .face / [data-mood] / MOOD_FRAMES）
// 延续立即模式 drawFaceBox() 的圆点/弧线画法，改用 lv_canvas 基元逐 1:1 重绘：
// 圆角框底/边框在 canvas 内用 draw_rect 画（照搬 fillRoundRect+drawRoundRect），
// 四态特征（圆眼/闭眼/X 眼/上下弧嘴/汗珠/大眼/张嘴）用 canvas 圆点/弧线/多边形重建；
// working / error 态的发光边框改用承载对象的 LVGL shadow 样式近似（对应预览
// text-shadow + box-shadow，与 LED 条发光同法）。canvas 缓冲用 TRUE_COLOR_ALPHA，
// 圆角框外保持透明，露出根屏底色 SCREEN_BG。
// 供总览卡片(04)/对话头(08)/开机动画(10) 复用：
//   lv_obj_t *face = faceCreate(parent, S);                       // 建 canvas 一次
//   faceUpdate(face, mood, working, brandColor, animFrame);        // 收帧只重绘
// 尺寸 S 在 create 时固定（总览三档 62/36/24、对话 40、开机 48）。
// ========================================================================

// canvas 内画实心圆：小方框 + LV_RADIUS_CIRCLE（照搬 drawFaceBox 的 fillCircle）。
static void faceDot(lv_obj_t *cv, int cx, int cy, int r, lv_color_t col) {
  lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
  d.bg_color = col; d.bg_opa = LV_OPA_COVER; d.radius = LV_RADIUS_CIRCLE;
  lv_canvas_draw_rect(cv, cx - r, cy - r, 2 * r + 1, 2 * r + 1, &d);
}

// canvas 内画 1px 线段（照搬 drawLine / drawFastHLine）。
static void faceLine(lv_obj_t *cv, int x1, int y1, int x2, int y2, lv_color_t col) {
  lv_point_t p[2] = {{(lv_coord_t)x1, (lv_coord_t)y1}, {(lv_coord_t)x2, (lv_coord_t)y2}};
  lv_draw_line_dsc_t d; lv_draw_line_dsc_init(&d);
  d.color = col; d.width = 1; d.opa = LV_OPA_COVER;
  lv_canvas_draw_line(cv, p, 2, &d);
}

// canvas 内画弧（照搬 drawCircleHelper 的半弧嘴）。start/end 角度：0=3 点钟，顺时针。
static void faceArc(lv_obj_t *cv, int cx, int cy, int r, int start, int end, int w, lv_color_t col) {
  lv_draw_arc_dsc_t d; lv_draw_arc_dsc_init(&d);
  d.color = col; d.width = w; d.opa = LV_OPA_COVER;
  lv_canvas_draw_arc(cv, cx, cy, r, start, end, &d);
}

// 建一张表情脸：SxS 的 TRUE_COLOR_ALPHA canvas（缓冲优先落 PSRAM）。
// 承载对象设圆角半径（供发光 shadow 取形），底色/边框/特征在 faceUpdate 里逐帧重画。
lv_obj_t *faceCreate(lv_obj_t *parent, int S) {
  lv_obj_t *cv = lv_canvas_create(parent);
  lv_obj_remove_style_all(cv);
  lv_obj_clear_flag(cv, LV_OBJ_FLAG_SCROLLABLE);
  size_t bufBytes = LV_CANVAS_BUF_SIZE_TRUE_COLOR_ALPHA(S, S);
  lv_color_t *buf = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM);
  if (!buf) buf = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf) return cv;                 // 分配失败：返回空 canvas，faceUpdate 会跳过
  lv_canvas_set_buffer(cv, buf, S, S, LV_IMG_CF_TRUE_COLOR_ALPHA);
  lv_obj_set_style_radius(cv, max(2, S / 8), LV_PART_MAIN);  // 发光 shadow 沿圆角描边
  return cv;
}

// 重绘一张表情脸：底色圆角框 + 边框 + 四态特征 + working/error 发光。
// mood: work/sleep/sweat/error；working 时脸主色/边框换品牌色并发光；idx 驱动动画帧。
void faceUpdate(lv_obj_t *cv, const char *mood, bool working, uint16_t brand, uint32_t idx) {
  if (!cv) return;
  lv_img_dsc_t *dsc = lv_canvas_get_img(cv);
  if (!dsc || !dsc->data) return;      // 缓冲分配失败：跳过
  int S = dsc->header.w;
  String m(mood ? mood : "sleep");
  bool err = (m == "error");

  uint16_t fc     = err ? DANGER : (working ? brand : FACE_IDLE);
  uint16_t border = err ? DANGER : (working ? brand : FACE_BORDER);
  lv_color_t col = lv565(fc);

  // 1) 底：清成全透明，再画圆角框 + 边框（照搬 fillRoundRect + drawRoundRect）。
  //    working 态原本描两圈 1px，用 2px 边框近似。
  lv_canvas_fill_bg(cv, lv_color_black(), LV_OPA_TRANSP);
  lv_draw_rect_dsc_t box; lv_draw_rect_dsc_init(&box);
  box.bg_color = lv565(FACE_BG); box.bg_opa = LV_OPA_COVER;
  box.radius = max(2, S / 8);
  box.border_width = working ? 2 : 1;
  box.border_color = lv565(border); box.border_opa = LV_OPA_COVER;
  lv_canvas_draw_rect(cv, 0, 0, S, S, &box);

  // 2) 特征坐标（与 drawFaceBox 完全一致，bx=by=0 局部系）
  int eyeR = max(1, S / 11);
  int elx = S * 32 / 100, erx = S * 68 / 100, ey = S * 40 / 100;
  int mcx = S / 2, my = S * 62 / 100, mr = max(2, S * 16 / 100);
  int arcW = max(1, S / 28);           // 嘴弧线宽（近似原双弧的加粗观感）

  if (err) {                            // >_< / ×_×：X 眼 + 扁嘴，全红
    for (int i = 0; i < 2; i++) {
      int ex = i ? erx : elx;
      faceLine(cv, ex - eyeR, ey - eyeR, ex + eyeR, ey + eyeR, col);
      faceLine(cv, ex - eyeR, ey + eyeR, ex + eyeR, ey - eyeR, col);
    }
    faceLine(cv, mcx - mr / 2, my, mcx - mr / 2 + mr, my, col);
  } else if (m == "sleep") {            // -_-：闭眼两横 + 扁嘴
    faceLine(cv, elx - eyeR, ey, elx + eyeR, ey, col);
    faceLine(cv, erx - eyeR, ey, erx + eyeR, ey, col);
    faceLine(cv, mcx - mr / 2, my, mcx - mr / 2 + mr, my, col);
  } else if (m == "sweat") {            // •⌓•：圆眼 + 上弧嘴 + 右上角汗珠
    faceDot(cv, elx, ey, eyeR, col);
    faceDot(cv, erx, ey, eyeR, col);
    faceArc(cv, mcx, my + mr, mr, 180, 360, arcW, col);   // ⌓ 上半弧
    int dx = S * 84 / 100, dy = S * 22 / 100, dr = max(2, S * 9 / 100);
    faceDot(cv, dx, dy, dr, lv565(DROP));
    lv_point_t tri[3] = {{(lv_coord_t)(dx - dr), (lv_coord_t)dy},
                         {(lv_coord_t)(dx + dr), (lv_coord_t)dy},
                         {(lv_coord_t)dx, (lv_coord_t)(dy - dr * 2)}};
    lv_draw_rect_dsc_t td; lv_draw_rect_dsc_init(&td);
    td.bg_color = lv565(DROP); td.bg_opa = LV_OPA_COVER;
    lv_canvas_draw_polygon(cv, tri, 3, &td);
  } else {                              // work：圆眼 + 下弧笑嘴（第 4 帧睁大眼，第 2 帧张嘴）
    bool big = (idx % 4 == 3);
    faceDot(cv, elx, ey, eyeR, col);
    faceDot(cv, erx, ey, eyeR, col);
    if (big) {                          // ◕ 睁大眼：眼外描一圈
      faceArc(cv, elx, ey, eyeR + 1, 0, 360, 1, col);
      faceArc(cv, erx, ey, eyeR + 1, 0, 360, 1, col);
    }
    faceArc(cv, mcx, my, mr, 0, 180, arcW, col);          // ‿ 下半弧
    if (idx % 4 == 1) faceDot(cv, mcx, my + mr / 3, max(1, mr / 3), col);  // ▿ 张嘴
  }

  // 3) 发光边框：working 或 error 时挂品牌色/红色 shadow（对应预览 box-shadow）。
  bool glow = working || err;
  lv_color_t gc = lv565(border);
  lv_obj_set_style_shadow_width(cv, glow ? max(6, S / 6) : 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(cv, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(cv, gc, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(cv, glow ? LV_OPA_60 : LV_OPA_TRANSP, LV_PART_MAIN);

  lv_obj_invalidate(cv);
}

// 验收演示（默认关）：把 FACE_DEMO 置 1 重刷，即可在真机屏上看到一排四态脸——
// work（working 品牌色发光）/ sleep / sweat（带汗珠）/ error（全红发光）。
#ifndef FACE_DEMO
#define FACE_DEMO 0
#endif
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

// ========================================================================
// LVGL 总览页：田字格（工单 04 · 对应预览 .ov-grid / .tile-card / .ov-foot）
// 用 LVGL grid 布局重建：按「运行中工具数」切格——1→整屏(c1)、2→左右对切(c2)、
// 3→2×2 田字格第 4 格空(c3)、4→满格(c3 档)。田字格 1px 分隔线用「页容器底色
// GRID_SEP + grid 1px 间隙露底」实现（照搬预览 .ov-grid 的 gap:1px 背景色技法）。
// 单格 = 表情脸(票03) / 工具名(大写) / 模型名(省略号截断) / 上下文行(LED 条票02 + %)
// 垂直居中堆叠；working 格用纵向渐变底(品牌色 20%→底色)近似预览 radial-gradient，
// 加品牌色 2px 内边框近似 box-shadow inset（真机径向渐变观感留 fog「效果精调」）。
// 三档字号/元件尺寸对应预览 .c1/.c2/.c3（字号就近映射到内置 Montserrat 10/12/14/20）。
// 结构随「工具数」变化才重建，同数时收帧只更新数据（脸/名/模型/条/%/角标/working 底）。
//   lv_obj_t *pg = overviewCreate(scr);                    // 建页容器 + 页脚一次
//   overviewUpdate(frame["tools"], date_ascii, time);      // 收帧刷新
// ========================================================================

// 单格档位（就近映射预览 .c1/.c2/.c3 的字号/元件尺寸；face 尺寸沿用 TS 的 62/36/24）
struct OvTier {
  int face, namePx, modelPx, pctPx, badgePx;  // 字号（px→内置字体就近取）
  int nSeg, segW, segH, segGap;               // 上下文 LED 条
  int pad, gap;                               // 卡片内边距 / 竖向堆叠间距
};
static const OvTier OV1 = {62, 20, 12, 14, 12, 10, 6, 13, 2, 10, 6};  // c1
static const OvTier OV2 = {36, 14, 10, 12, 10,  8, 5, 10, 2, 10, 6};  // c2
static const OvTier OV3 = {24, 12, 10, 10, 10,  5, 4,  7, 1,  6, 3};  // c3

// px 字号 → 已启用的内置 Montserrat 字体（lv_conf.h：10/12/14/20/48）
static const lv_font_t *ovFont(int px) {
  if (px >= 20) return &lv_font_montserrat_20;
  if (px >= 14) return &lv_font_montserrat_14;
  if (px >= 12) return &lv_font_montserrat_12;
  return &lv_font_montserrat_10;
}

// 一格所持有的控件（结构稳定时只更新这些控件的数据，不重建）
struct TileW {
  lv_obj_t *card, *face, *name, *model, *ctxRow, *bar, *pct, *badge;
};

lv_obj_t   *ovPage    = nullptr;      // grid 页容器
lv_obj_t   *ovFootLbl = nullptr;      // 底部页脚药丸（屏幕子级，浮在网格上层）
lv_obj_t   *ovEmpty   = nullptr;      // 第 4 格空格斜纹（count==3 时）
lv_obj_t   *ovNoAi    = nullptr;      // 无工具时的居中提示
TileW       ovTiles[4] = {};
int         ovLastCount = -1;         // 上帧工具数：变化才重建结构
static lv_coord_t ovCols[3], ovRows[3];  // grid 轨道（lv_set_grid_dsc_array 需常驻）

static const OvTier *ovTierFor(int n) { return n <= 1 ? &OV1 : (n == 2 ? &OV2 : &OV3); }

// 把 dim 切成 n 条整数轨道（含 1px 间隙），末尾放 LV_GRID_TEMPLATE_LAST。
static void ovTracks(lv_coord_t *dsc, int n, int dim) {
  if (n == 1) { dsc[0] = dim; dsc[1] = LV_GRID_TEMPLATE_LAST; return; }
  dsc[0] = (dim - 1) / 2;            // 左/上格
  dsc[1] = (dim - 1) - dsc[0];      // 右/下格（+1px 间隙 = dim）
  dsc[2] = LV_GRID_TEMPLATE_LAST;
}

// 建一格的控件树（脸尺寸/字号在 tier 固定，故随结构重建）：卡片(grid 单元)内 flex 竖排。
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

  tw.face = faceCreate(card, tp->face);   // 票 03 表情脸

  tw.name = lv_label_create(card);
  lv_obj_set_style_text_font(tw.name, ovFont(tp->namePx), LV_PART_MAIN);

  tw.model = lv_label_create(card);
  lv_obj_set_style_text_font(tw.model, ovFont(tp->modelPx), LV_PART_MAIN);
  lv_obj_set_width(tw.model, cellW - 2 * tp->pad);      // 定宽 → 省略号截断
  lv_label_set_long_mode(tw.model, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(tw.model, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

  tw.ctxRow = lv_obj_create(card);        // 上下文行：LED 条 + 百分比
  lv_obj_remove_style_all(tw.ctxRow);
  lv_obj_clear_flag(tw.ctxRow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(tw.ctxRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(tw.ctxRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(tw.ctxRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(tw.ctxRow, 6, LV_PART_MAIN);
  tw.bar = ledBarCreate(tw.ctxRow, tp->nSeg, tp->segW, tp->segH, tp->segGap);  // 票 02
  tw.pct = lv_label_create(tw.ctxRow);
  lv_obj_set_style_text_font(tw.pct, ovFont(tp->pctPx), LV_PART_MAIN);

  tw.badge = lv_label_create(card);       // 多会话角标 ×N（浮动右上角，脱离 flex）
  lv_obj_add_flag(tw.badge, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_style_text_font(tw.badge, ovFont(tp->badgePx), LV_PART_MAIN);
  lv_obj_set_style_text_color(tw.badge, lv565(BADGE_C), LV_PART_MAIN);
  lv_obj_align(tw.badge, LV_ALIGN_TOP_RIGHT, -tp->pad + 1, tp->pad - 4);
  lv_obj_add_flag(tw.badge, LV_OBJ_FLAG_HIDDEN);
  return tw;
}

// 画第 4 格斜纹空格（照搬立即模式 drawEmptyTile 的 45° 暗纹）到一张 cellW×cellH canvas。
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
  for (int d = -cellH; d < cellW; d += 13)
    faceLine(cv, d, cellH, d + cellH, 0, hatch);   // 复用票03 的 canvas 画线
  return cv;
}

// 结构重建：工具数变了才调。清旧格 → 定 grid 轨道 → 按档建格（含空格/无工具提示）。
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

  if (n <= 0) {                          // 无工具：居中提示（照搬旧 "NO AI RUNNING"）
    lv_obj_set_layout(ovPage, 0);   // 0 = 无布局（LVGL 8 无 LV_LAYOUT_NONE 常量）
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
  int real = (n >= 4) ? 4 : n;           // 真实格数（n==3 时第 4 格留空）
  for (int i = 0; i < real; i++) {
    int col = i % 2, row = i / 2;
    int cellW = ovCols[cols == 1 ? 0 : col];
    ovTiles[i] = ovBuildTile(ovPage, tp, col, row, cellW);
  }
  if (n == 3)                            // 第 4 格（col1,row1）斜纹空格
    ovEmpty = ovBuildEmpty(ovPage, 1, 1, ovCols[1], ovRows[1]);

  if (ovFootLbl) lv_obj_move_foreground(ovFootLbl);  // 页脚保持最上层
}

// 更新一格数据（结构不变时每帧调）：脸/名/模型/上下文条/百分比/角标 + working 底与边框。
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

  // working 底：纵向渐变(品牌色 20%→底色)近似预览 radial-gradient；+2px 品牌内边框。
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

// 建总览页容器 + 页脚（一次）。页容器铺满屏，底色 = GRID_SEP，供 grid 1px 间隙露出分隔线。
lv_obj_t *overviewCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(GRID_SEP), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_all(page, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_row(page, 1, LV_PART_MAIN);      // 田字格 1px 分隔线
  lv_obj_set_style_pad_column(page, 1, LV_PART_MAIN);
  ovPage = page;

  // 页脚药丸：日期 + 时间，居中贴底，浮在网格上层（预览 .ov-foot）。挂 parent 而非 page，
  // 避免被 grid 布局接管；建在 page 之后 → 天然最上层。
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

  ovLastCount = -1;    // 强制首帧重建结构
  return page;
}

// 收帧刷新总览页：工具数变了先重建结构，再逐格更新数据 + 页脚。
void overviewUpdate(JsonArrayConst tools, const char *footDate, const char *footTime) {
  if (!ovPage) return;
  int n = tools.size();
  if (n != ovLastCount) { overviewRebuild(n); ovLastCount = n; }
  const OvTier *tp = ovTierFor(n);
  int real = (n >= 4) ? 4 : n;
  for (int i = 0; i < real; i++)
    ovUpdateTile(ovTiles[i], tools[i], tp);

  String foot(footDate ? footDate : "");
  if (foot.length() && footTime && strlen(footTime)) foot += " \xC2\xB7 ";  // “ · ” 分隔
  if (footTime) foot += footTime;
  lv_label_set_text(ovFootLbl, foot.c_str());
  lv_obj_align(ovFootLbl, LV_ALIGN_BOTTOM_MID, 0, -5);
}

// 验收演示（默认关）：把 OVERVIEW_DEMO 置 1 重刷，喂一组 3 工具测试帧，即可在真机屏上
// 看到 2×2 田字格：claude(working 发光/×2 角标) / codex(sweat/hot 红条) / grok(sleep) + 空格斜纹。
#ifndef OVERVIEW_DEMO
#define OVERVIEW_DEMO 0
#endif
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
  overviewUpdate(tools, "07-16 WED", "14:32");   // JsonArray → JsonArrayConst 隐式转换
}
#endif

// ========================================================================
// LVGL 时钟页 + 屏保页（工单 06 · 对应预览 .clock-page / .saver-page）
// 两个垂直居中的轻量页：flex 竖排 + 居中对齐，收帧只更新文本/可见性/呼吸透明度。
//   lv_obj_t *pg = clockCreate(scr);                                   // 建树一次
//   clockUpdate(date, date_ascii, time, weather);                     // 收帧刷新
//   lv_obj_t *sv = saverCreate(scr);  saverUpdate(time);              // 同上（呼吸靠 animFrame）
// 中文（周X / 城市 / 现象）用票 05 的 &lv_font_noto_sc_12；大字时间用内置
// montserrat_48（lv_conf 已开），琥珀发光用 label shadow 样式近似（对应预览
// text-shadow）。屏保页无中文：星星 ✦·✧ 字库无该字形，用 ★·☆ 近似（字库已含），
// 机器人 [-_-]/zZ 为纯 ASCII 文本（非表情脸组件）。
// ========================================================================

// 从 daemon 中文 date（"2026年7月16日 周三"）取末段"周X"；取不到返回空串。
static String clockWeekday(const char *dateCn) {
  String d(dateCn ? dateCn : "");
  int sp = d.lastIndexOf(' ');
  return sp >= 0 ? d.substring(sp + 1) : "";
}

lv_obj_t *clkPage = nullptr, *clkDate = nullptr, *clkTime = nullptr, *clkWx = nullptr;

// 建时钟页：flex 竖排居中（预览 .clock-page gap:4px）。日期(小灰) / 大字琥珀时间(发光) / 天气行。
lv_obj_t *clockCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(page, 4, LV_PART_MAIN);
  clkPage = page;

  // 日期行（.clk-date）：MM-DD · 周X，小号灰字，字间距近似 letter-spacing:.18em
  clkDate = lv_label_create(page);
  lv_obj_set_style_text_font(clkDate, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(clkDate, lv565(CLK_DATE), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(clkDate, 2, LV_PART_MAIN);

  // 大字时间（.clk-time）：50px→montserrat_48，琥珀色 + shadow 光晕近似 text-shadow 发光
  clkTime = lv_label_create(page);
  lv_obj_set_style_text_font(clkTime, &lv_font_montserrat_48, LV_PART_MAIN);
  lv_obj_set_style_text_color(clkTime, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_pad_ver(clkTime, 4, LV_PART_MAIN);          // 预览 margin:4px 0
  lv_obj_set_style_shadow_color(clkTime, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_shadow_width(clkTime, 16, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(clkTime, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(clkTime, LV_OPA_40, LV_PART_MAIN);

  // 天气行（.clk-weather）：城市·现象·当前温度（高亮）（tmin~tmax）；当前温度用 recolor 高亮 #cfd8e6
  clkWx = lv_label_create(page);
  lv_obj_set_style_text_font(clkWx, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(clkWx, lv565(CLK_WX), LV_PART_MAIN);
  lv_label_set_recolor(clkWx, true);
  return page;
}

// 收帧刷新时钟页：日期行(date_ascii 取 MM-DD + date 取周X) / 时间 / 天气(None 隐藏)。
void clockUpdate(const char *dateCn, const char *dateAscii, const char *time, JsonObjectConst weather) {
  if (!clkPage) return;

  String head(dateAscii ? dateAscii : "");
  int sp = head.indexOf(' ');
  if (sp > 0) head = head.substring(0, sp);      // "07-16 WED" → "07-16"
  String wd = clockWeekday(dateCn);
  String dateRow = head;
  if (wd.length()) { dateRow += " \xC2\xB7 "; dateRow += wd; }   // " · "
  lv_label_set_text(clkDate, dateRow.c_str());

  lv_label_set_text(clkTime, (time && strlen(time)) ? time : "--:--");

  if (weather.isNull()) {
    lv_obj_add_flag(clkWx, LV_OBJ_FLAG_HIDDEN);
  } else {
    int temp = weather["temp"] | 0, tmin = weather["tmin"] | 0, tmax = weather["tmax"] | 0;
    String wx(weather["city"] | "");
    if (wx.length()) wx += " \xC2\xB7 ";
    wx += (const char *)(weather["desc"] | "");
    wx += " \xC2\xB7 ";
    // 当前温度高亮（预览 .clk-weather b 为 #cfd8e6 加粗）：recolor 只改色不改字重，
    // 且 noto_sc 无粗体字形，故仅做 #cfd8e6 高亮近似，不加粗（° = \xC2\xB0）。
    wx += "#cfd8e6 " + String(temp) + "\xC2\xB0#";
    wx += "\xEF\xBC\x88" + String(tmin) + "\xC2\xB0~" + String(tmax) + "\xC2\xB0\xEF\xBC\x89";  // 全角（）
    lv_label_set_text(clkWx, wx.c_str());
    lv_obj_clear_flag(clkWx, LV_OBJ_FLAG_HIDDEN);
  }
}

// 呼吸/闪烁近似：animFrame 每收一帧 +1（约 1Hz）。6 帧三角波在 [loPct,hiPct] 往返，
// phase 制造星星错峰（对应预览 twinkle 的 animation-delay 与 breathe-slow 呼吸）。
static lv_opa_t breatheOpa(uint32_t frame, uint32_t phase, int loPct, int hiPct) {
  const uint32_t P = 6;
  uint32_t pos = (frame + phase) % P;
  uint32_t tri = pos <= P / 2 ? pos : P - pos;   // 0..3..0
  int pct = loPct + (hiPct - loPct) * (int)tri / (int)(P / 2);
  return (lv_opa_t)(pct * 255 / 100);
}

lv_obj_t *svPage = nullptr, *svStars[3] = {}, *svRobot = nullptr, *svZz = nullptr, *svTime = nullptr;

// 屏保页内的透明 flex 行：主轴居中 + padCol 列间距，cross 控制交叉轴对齐
// （星星行居中、机器人行底对齐让大小字贴底）。收敛星星行/机器人行的重复样板。
static lv_obj_t *saverRow(lv_obj_t *parent, int padCol, lv_flex_align_t cross) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, cross, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, padCol, LV_PART_MAIN);
  return row;
}

// 建屏保页：flex 竖排居中（预览 .saver-page gap:10px）。星星行 / 机器人+zZ / 小字时间。
lv_obj_t *saverCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(page, 10, LV_PART_MAIN);
  svPage = page;

  // 星星行（.saver-stars gap:26px）：★ · ☆（预览 ✦·✧ 字库无该字形，用字库已含的 ★/·/☆ 近似）
  lv_obj_t *stars = saverRow(page, 26, LV_FLEX_ALIGN_CENTER);
  const char *glyph[3] = {"\xE2\x98\x85", "\xC2\xB7", "\xE2\x98\x86"};  // ★ · ☆
  for (int i = 0; i < 3; i++) {
    lv_obj_t *l = lv_label_create(stars);
    lv_obj_set_style_text_font(l, &lv_font_noto_sc_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, lv565(SAVER_STAR), LV_PART_MAIN);
    lv_label_set_text(l, glyph[i]);
    svStars[i] = l;
  }

  // 机器人行：[-_-] + zZ（纯 ASCII 文本，非表情脸组件），一行水平居中、底对齐让大小字贴底
  lv_obj_t *row = saverRow(page, 4, LV_FLEX_ALIGN_END);
  svRobot = lv_label_create(row);
  lv_obj_set_style_text_font(svRobot, &lv_font_montserrat_20, LV_PART_MAIN);  // 预览 21px
  lv_obj_set_style_text_color(svRobot, lv565(SAVER_BOT), LV_PART_MAIN);
  lv_label_set_text(svRobot, "[-_-]");
  svZz = lv_label_create(row);
  lv_obj_set_style_text_font(svZz, &lv_font_montserrat_12, LV_PART_MAIN);     // 预览 11px
  lv_obj_set_style_text_color(svZz, lv565(SAVER_STAR), LV_PART_MAIN);
  lv_label_set_text(svZz, "zZ");

  // 小字时间（.saver-time 15px）
  svTime = lv_label_create(page);
  lv_obj_set_style_text_font(svTime, &lv_font_montserrat_14, LV_PART_MAIN);
  lv_obj_set_style_text_color(svTime, lv565(SAVER_TIME), LV_PART_MAIN);
  return page;
}

// 收帧刷新屏保页：时间 + 呼吸/闪烁透明度（星星错峰 twinkle，机器人/zZ 呼吸）。
void saverUpdate(const char *time) {
  if (!svPage) return;
  lv_label_set_text(svTime, (time && strlen(time)) ? time : "--:--");
  for (int i = 0; i < 3; i++)
    lv_obj_set_style_opa(svStars[i], breatheOpa(animFrame, i * 2, 25, 100), LV_PART_MAIN);
  lv_obj_set_style_opa(svRobot, breatheOpa(animFrame, 0, 35, 80), LV_PART_MAIN);
  lv_obj_set_style_opa(svZz, breatheOpa(animFrame, 0, 35, 80), LV_PART_MAIN);
}

// 验收演示（默认关）：CLOCK_DEMO 置 1 → 时钟页（07-16 · 周三 / 琥珀数码钟 / 深圳·多云·31°）；
// SAVER_DEMO 置 1 → 屏保页（★·☆ / [-_-] zZ / 01:30）。
#ifndef CLOCK_DEMO
#define CLOCK_DEMO 0
#endif
#if CLOCK_DEMO
void clockDemo(lv_obj_t *parent) {
  clockCreate(parent);
  StaticJsonDocument<256> doc;
  JsonObject w = doc.createNestedObject("weather");
  w["city"] = "\xE6\xB7\xB1\xE5\x9C\xB3";  // 深圳
  w["desc"] = "\xE5\xA4\x9A\xE4\xBA\x91";  // 多云
  w["temp"] = 31; w["tmin"] = 26; w["tmax"] = 33;
  clockUpdate("2026\xE5\xB9\xB4""7\xE6\x9C\x88""16\xE6\x97\xA5 \xE5\x91\xA8\xE4\xB8\x89",  // 2026年7月16日 周三
              "07-16 WED", "14:32", doc["weather"].as<JsonObjectConst>());
}
#endif

#ifndef SAVER_DEMO
#define SAVER_DEMO 0
#endif
#if SAVER_DEMO
void saverDemo(lv_obj_t *parent) {
  saverCreate(parent);
  saverUpdate("01:30");
}
#endif

// ========================================================================
// LVGL 系统页：CPU / 内存双大数值 + 分段条 + 网速/电量副行 + 页脚（工单 07 ·
// 对应预览 .sys-page / .sys-stats / .stat / .sys-sub / .foot-time）
// 照搬立即模式 pageSystem()/drawStat()/fmtSpeed() 的尺寸/配色/箭头/电量壳，两处升级：
//   · 大数值用内置 Montserrat 34（就近预览 .stat-val 33px），小 % 用 14（≈15px），
//     发光用 label shadow 近似预览 text-shadow（与 LED/脸发光同法）；
//   · 标签 CPU（英文）与 内存（中文）统一用票 05 的 Noto Sans SC 12（字库含全 ASCII，
//     两标签同字号更整齐）；副行箭头 ↓↑ / 点 · 也走该字库真字形，不再画三角。
// 6 段条复用票 02 ledBarCreate/Update；电量壳用 lv_obj 描边 + 正极凸点 + GOOD 填充。
// 结构建一次，收帧只更新数据：
//   lv_obj_t *pg = systemCreate(scr);                       // 建页 + 全部控件
//   systemUpdate(frame["system"], date_ascii, time);        // 收帧刷新
// ========================================================================

// 网速拆成「数值 + 单位」两段（对应预览 ↓ <b>1.5</b> M/s）：≥1MB/s 用 M/s 一位小数，
// 否则 K/s 取整——与立即模式 fmtSpeed() 的档位/精度一致，只是分开输出便于给数值上高亮色。
static void fmtSpeedParts(float kbps, char *val, size_t vn, char *unit, size_t un) {
  if (kbps >= 1024.0f) { snprintf(val, vn, "%.1f", kbps / 1024.0f); snprintf(unit, un, "M/s"); }
  else                 { snprintf(val, vn, "%.0f", kbps);           snprintf(unit, un, "K/s"); }
}

// 一张数值卡所持有的、收帧要更新的控件（数字 + 6 段条；卡色/字号建时即固定）
struct StatW { lv_obj_t *num; lv_obj_t *bar; uint16_t sc; };

lv_obj_t *sysPage    = nullptr;   // 页容器
lv_obj_t *sysBody    = nullptr;   // 居中列：sys-stats + sys-sub（无数据时整列隐藏）
lv_obj_t *sysDown    = nullptr;   // 副行：↓ 下行速度（recolor 高亮数值）
lv_obj_t *sysUp      = nullptr;   // 副行：↑ 上行速度
lv_obj_t *sysBattFill= nullptr;   // 电量壳内绿色填充（收帧改宽度）
lv_obj_t *sysPct     = nullptr;   // 电量百分比
lv_obj_t *sysFoot    = nullptr;   // 页脚 date · time（浮动贴底）
lv_obj_t *sysNoData  = nullptr;   // 无 system 数据时的居中提示
StatW     sysCpu = {}, sysMem = {};

// 建一列数值卡（预览 .stat）：大数值 + 小 %（基线对齐） / 标签 / 6 段条，竖向堆叠。
static StatW sysBuildStat(lv_obj_t *parent, uint16_t sc, const char *label) {
  StatW st = {}; st.sc = sc;
  lv_obj_t *col = lv_obj_create(parent);
  lv_obj_remove_style_all(col);
  lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_hor(col, 16, LV_PART_MAIN);   // 预览 .stat padding:0 18px（就近 16）
  lv_obj_set_style_pad_row(col, 4, LV_PART_MAIN);    // 预览 .stat gap:4px

  // 数值行：大数字 + 小 %，底部对齐（近似预览 <i> 内联基线）
  lv_obj_t *valRow = lv_obj_create(col);
  lv_obj_remove_style_all(valRow);
  lv_obj_clear_flag(valRow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(valRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(valRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(valRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(valRow, 1, LV_PART_MAIN);  // 预览 <i> margin-left:1px

  st.num = lv_label_create(valRow);
  lv_obj_set_style_text_font(st.num, &lv_font_montserrat_34, LV_PART_MAIN);
  lv_obj_set_style_text_color(st.num, lv565(sc), LV_PART_MAIN);
  // 发光近似预览 text-shadow:0 0 9px（label 矩形 shadow，暗底上读作数值柔光）
  lv_obj_set_style_shadow_width(st.num, 9, LV_PART_MAIN);
  lv_obj_set_style_shadow_spread(st.num, -2, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(st.num, lv565(sc), LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(st.num, LV_OPA_40, LV_PART_MAIN);
  lv_label_set_text(st.num, "0");

  lv_obj_t *pct = lv_label_create(valRow);            // 小号 %（预览 <i> 15px opacity .65）
  lv_obj_set_style_text_font(pct, &lv_font_montserrat_14, LV_PART_MAIN);
  lv_obj_set_style_text_color(pct, lv565(sc), LV_PART_MAIN);
  lv_obj_set_style_text_opa(pct, LV_OPA_60, LV_PART_MAIN);
  lv_obj_set_style_pad_bottom(pct, 3, LV_PART_MAIN);  // 抬离底线，贴近大字基线
  lv_label_set_text(pct, "%");

  lv_obj_t *lbl = lv_label_create(col);               // 标签 CPU / 内存（Noto SC 12）
  lv_obj_set_style_text_font(lbl, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(lbl, lv565(STAT_LABEL), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(lbl, 2, LV_PART_MAIN);  // 预览 letter-spacing:.18em
  lv_label_set_text(lbl, label);

  st.bar = ledBarCreate(col, 6, 7, 5, 2);             // 预览 .stat-bar：6×(7×5) gap2
  return st;
}

// 建系统页全部控件（一次）。页容器铺满屏、深色底；居中列放两卡 + 副行；页脚浮动贴底。
lv_obj_t *systemCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  sysPage = page;

  // 居中列（预览 .sys-page 竖向居中，gap 16）：sys-stats 在上、sys-sub 在下。
  sysBody = lv_obj_create(page);
  lv_obj_remove_style_all(sysBody);
  lv_obj_clear_flag(sysBody, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(sysBody, LV_PCT(100), LV_PCT(100));
  lv_obj_set_flex_flow(sysBody, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(sysBody, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(sysBody, 16, LV_PART_MAIN);

  // sys-stats：两卡并排 + 卡间 1px 竖分隔线（预览 .stat::after）
  lv_obj_t *stats = lv_obj_create(sysBody);
  lv_obj_remove_style_all(stats);
  lv_obj_clear_flag(stats, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(stats, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(stats, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(stats, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  sysCpu = sysBuildStat(stats, CPU_C, "CPU");
  lv_obj_t *divider = lv_obj_create(stats);           // 卡间竖分隔线
  lv_obj_remove_style_all(divider);
  lv_obj_set_size(divider, 1, 48);
  lv_obj_set_style_bg_color(divider, lv565(DIVIDER), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, LV_PART_MAIN);
  sysMem = sysBuildStat(stats, MEM_C, "\xE5\x86\x85\xE5\xAD\x98");  // “内存”

  // sys-sub：↓速 · ↑速 · 电量壳 · pct（预览 .sys-sub，gap 9）
  lv_obj_t *sub = lv_obj_create(sysBody);
  lv_obj_remove_style_all(sub);
  lv_obj_clear_flag(sub, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(sub, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(sub, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(sub, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(sub, 9, LV_PART_MAIN);

  sysDown = lv_label_create(sub);                     // ↓ 下行速度（recolor 高亮数值）
  lv_obj_set_style_text_font(sysDown, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysDown, lv565(SYS_SUB), LV_PART_MAIN);
  lv_label_set_recolor(sysDown, true);
  lv_label_set_text(sysDown, "");

  lv_obj_t *dot1 = lv_label_create(sub);              // 分隔点 ·
  lv_obj_set_style_text_font(dot1, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(dot1, lv565(SYS_DOT), LV_PART_MAIN);
  lv_label_set_text(dot1, "\xC2\xB7");

  sysUp = lv_label_create(sub);                       // ↑ 上行速度
  lv_obj_set_style_text_font(sysUp, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysUp, lv565(SYS_SUB), LV_PART_MAIN);
  lv_label_set_recolor(sysUp, true);
  lv_label_set_text(sysUp, "");

  lv_obj_t *dot2 = lv_label_create(sub);
  lv_obj_set_style_text_font(dot2, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(dot2, lv565(SYS_DOT), LV_PART_MAIN);
  lv_label_set_text(dot2, "\xC2\xB7");

  // 电量壳：22×11 描边框 + 右侧正极凸点 + 内部 GOOD 填充（预览 .batt-shell）
  lv_obj_t *shell = lv_obj_create(sub);
  lv_obj_remove_style_all(shell);
  lv_obj_clear_flag(shell, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(shell, 22, 11);
  lv_obj_set_style_radius(shell, 2, LV_PART_MAIN);
  lv_obj_set_style_border_width(shell, 1, LV_PART_MAIN);
  lv_obj_set_style_border_color(shell, lv565(BATT_BD), LV_PART_MAIN);
  lv_obj_set_style_border_opa(shell, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_all(shell, 1, LV_PART_MAIN);   // 内容区 = 22-2边框-2内边距 = 18px
  lv_obj_add_flag(shell, LV_OBJ_FLAG_OVERFLOW_VISIBLE);  // 让正极凸点能画到壳右外侧不被裁剪
  sysBattFill = lv_obj_create(shell);                 // 绿色电量填充（宽度按 pct 更新）
  lv_obj_remove_style_all(sysBattFill);
  lv_obj_set_style_height(sysBattFill, LV_PCT(100), LV_PART_MAIN);
  lv_obj_set_width(sysBattFill, 0);
  lv_obj_set_style_radius(sysBattFill, 1, LV_PART_MAIN);
  lv_obj_set_style_bg_color(sysBattFill, lv565(GOOD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(sysBattFill, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(sysBattFill, 4, LV_PART_MAIN);  // 预览 box-shadow:0 0 4px good
  lv_obj_set_style_shadow_color(sysBattFill, lv565(GOOD), LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(sysBattFill, LV_OPA_50, LV_PART_MAIN);
  lv_obj_align(sysBattFill, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t *nub = lv_obj_create(shell);               // 正极凸点（壳右外侧）
  lv_obj_remove_style_all(nub);
  lv_obj_set_size(nub, 2, 5);
  lv_obj_set_style_bg_color(nub, lv565(BATT_BD), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(nub, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_align(nub, LV_ALIGN_OUT_RIGHT_MID, 0, 0);

  sysPct = lv_label_create(sub);                      // 电量百分比（预览 <b>88%</b>）
  lv_obj_set_style_text_font(sysPct, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysPct, lv565(SYS_SUB_B), LV_PART_MAIN);
  lv_label_set_text(sysPct, "");

  // 页脚 date · time：ASCII，浮动贴底（脱离居中列布局，预览 .foot-time）
  sysFoot = lv_label_create(page);
  lv_obj_add_flag(sysFoot, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_style_text_font(sysFoot, &lv_font_montserrat_10, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysFoot, lv565(FOOT_TIME), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(sysFoot, 1, LV_PART_MAIN);
  lv_obj_align(sysFoot, LV_ALIGN_BOTTOM_MID, 0, -6);
  lv_label_set_text(sysFoot, "");

  // 无 system 数据提示（照搬立即模式 "NO SYSTEM DATA"），默认隐藏
  sysNoData = lv_label_create(page);
  lv_obj_add_flag(sysNoData, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_set_style_text_font(sysNoData, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_set_style_text_color(sysNoData, lv565(FACE_IDLE), LV_PART_MAIN);
  lv_label_set_text(sysNoData, "NO SYSTEM DATA");
  lv_obj_center(sysNoData);
  lv_obj_add_flag(sysNoData, LV_OBJ_FLAG_HIDDEN);
  return page;
}

// 刷新一列数值卡：数字 + 6 段条（onN = 四舍五入到 6 段；系统页占用不变红，hot=false）。
static void sysUpdateStat(StatW &st, int val) {
  if (!st.num) return;
  char num[8]; snprintf(num, sizeof(num), "%d", constrain(val, 0, 100));
  lv_label_set_text(st.num, num);
  int onN = (int)lround(constrain(val, 0, 100) / 100.0 * 6);
  ledBarUpdate(st.bar, onN, lv565(st.sc), false);
}

// 收帧刷新系统页：无 system 数据 → 提示；否则双卡数字/条 + 网速/电量副行 + 页脚。
void systemUpdate(JsonObjectConst s, const char *footDate, const char *footTime) {
  if (!sysPage) return;
  if (s.isNull()) {
    lv_obj_add_flag(sysBody, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sysFoot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(sysNoData, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_clear_flag(sysBody, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(sysFoot, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(sysNoData, LV_OBJ_FLAG_HIDDEN);

  sysUpdateStat(sysCpu, s["cpu"] | 0);
  sysUpdateStat(sysMem, s["mem"] | 0);

  // 副行网速：数值高亮，箭头/单位保持次要色（SYS_SUB）。recolor 需内联 hex，
  // #cfd8e6 即 SYS_SUB_B（0xcf,0xd8,0xe6）——改配色时两处需同步。
  char dv[12], du[8], uv[12], uu[8];
  fmtSpeedParts(s["down_kbps"] | 0.0f, dv, sizeof(dv), du, sizeof(du));
  fmtSpeedParts(s["up_kbps"]   | 0.0f, uv, sizeof(uv), uu, sizeof(uu));
  lv_label_set_text(sysDown, (String("\xE2\x86\x93 #cfd8e6 ") + dv + "# " + du).c_str());  // ↓
  lv_label_set_text(sysUp,   (String("\xE2\x86\x91 #cfd8e6 ") + uv + "# " + uu).c_str());  // ↑

  // 电量：填充宽度按 pct 占内容区 18px；百分比文本
  JsonObjectConst bat = s["battery"];
  int pct = bat.isNull() ? 0 : (bat["pct"] | 0);
  pct = constrain(pct, 0, 100);
  lv_obj_set_width(sysBattFill, (lv_coord_t)lround(pct / 100.0 * 18));
  lv_label_set_text(sysPct, (String(pct) + "%").c_str());

  // 页脚 date + time：spec 要求 ASCII（date_ascii/time），分隔沿用立即模式 pageSystem
  // 的两个空格——内置 Montserrat 10 不含中点 U+00B7，用不了预览里的「·」，退回 ASCII。
  String foot(footDate ? footDate : "");
  if (foot.length() && footTime && strlen(footTime)) foot += "  ";
  if (footTime) foot += footTime;
  lv_label_set_text(sysFoot, foot.c_str());
  lv_obj_align(sysFoot, LV_ALIGN_BOTTOM_MID, 0, -6);
}

// 验收演示（默认关）：把 SYSTEM_DEMO 置 1 重刷，喂一组测试帧，真机屏上应看到：
// CPU 42%（蓝，3/6 段）/ 内存 67%（紫中文标签，4/6 段）双卡 + 竖分隔线；
// 副行 ↓ 1.5 M/s · ↑ 256 K/s · [电量壳 88%]88%；页脚 07-16 WED · 14:32。
#ifndef SYSTEM_DEMO
#define SYSTEM_DEMO 0
#endif
#if SYSTEM_DEMO
void systemDemo(lv_obj_t *parent) {
  systemCreate(parent);
  StaticJsonDocument<256> doc;
  JsonObject s = doc.createNestedObject("system");
  s["cpu"] = 42; s["mem"] = 67;
  s["down_kbps"] = 1536.0; s["up_kbps"] = 256.0;
  s.createNestedObject("battery")["pct"] = 88;
  systemUpdate(s, "07-16 WED", "14:32");
}
#endif

// ========================================================================
// LVGL 对话字幕页（工单 08 · 对应预览 .chat-page / .chat-head / .chat-lines）
// 仅渲染一比一，不涉及语音链路（语音在阶段四）。竖排 flex：头部（票03 表情脸 40px +
// 「小智」名 + 中文状态）→ 字幕区（底部对齐向上堆叠最近几行，你/智前缀 + 中文句，末行
// 闪烁光标）→ 页脚 date·time。头部脸恒为 working（CHATC 青色发光），三态就近映射：
// listening/speaking→work，thinking→sweat；中文状态取 chat.state 映射（预览 CHAT_LABELS）。
// 字幕行用 LVGL recolor 内联着色前缀（你=蓝 #7fa8ff / 智=绿 #33e07a），句子体 TEXT_C；
// 末行 ai 追加青色光标「│」（预览 ▍ 不在 GB2312 字库，就近取竖线；按帧奇偶闪烁，约 1Hz）。
//   lv_obj_t *pg = chatCreate(scr);                 // 建控件树一次
//   chatUpdate(frame["chat"], date_ascii, time);    // 收帧刷新
// ========================================================================

// state → 中文状态标签（预览 CHAT_LABELS）
static const char *chatLabelFor(const String &st) {
  if (st == "listening") return "聆听中…";
  if (st == "thinking")  return "思考中…";
  return "回答中";                 // speaking / 缺省
}
// state → 表情脸 mood（四态脸就近映射：思考=sweat 专注，其余=work）
static const char *chatMoodFor(const String &st) {
  return (st == "thinking") ? "sweat" : "work";
}

lv_obj_t *chatPage     = nullptr;   // flex 列页容器
lv_obj_t *chatFaceObj  = nullptr;   // 头部表情脸（票03，40px，CHATC 发光）
lv_obj_t *chatNameLbl  = nullptr;   // 「小智」
lv_obj_t *chatStateLbl = nullptr;   // 聆听中/思考中/回答中
lv_obj_t *chatLinesBox = nullptr;   // 字幕区（底部对齐向上堆叠，超出裁剪）
lv_obj_t *chatFootLbl  = nullptr;   // 页脚 date · time
int       chatLineCnt  = -1;        // 上帧字幕行数：变化才重建行标签

// 建一条字幕行标签（noto_sc_12，整宽自动换行，recolor 内联前缀色，行距近似 line-height 1.45）
static void chatMakeLine(lv_obj_t *box) {
  lv_obj_t *l = lv_label_create(box);
  lv_obj_set_style_text_font(l, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(l, lv565(TEXT_C), LV_PART_MAIN);
  lv_obj_set_style_text_line_space(l, 5, LV_PART_MAIN);   // 12px×0.45≈5px 行距
  lv_label_set_recolor(l, true);
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
}

// 字幕行数变了才重建（清空重建 N 个标签）；同数时 chatUpdate 只更新文本。
static void chatRebuildLines(int n) {
  lv_obj_clean(chatLinesBox);
  for (int i = 0; i < n; i++) chatMakeLine(chatLinesBox);
}

// 一行 recolor 文本：前缀（你蓝/智绿）+ 句子体；末行 ai 追加青色闪烁光标。
// 句子体先剔除 '#'，避免与 LVGL recolor 标记冲突。
static String chatLineMarkup(const char *role, const char *text, bool cursor) {
  String body(text ? text : "");
  body.replace("#", "");
  bool user = String(role) == "user";
  String s = user ? "#7fa8ff 你# " : "#33e07a 智# ";   // 预览 .chat-line user/ai 前缀色
  s += body;
  if (cursor) s += "#7fd4ff │#";                       // CHATC 青光标（预览 ▍ 就近取 │）
  return s;
}

// 建对话页控件树（一次）：头部（脸+名+状态）→ 字幕区（grow 撑满，底部对齐）→ 页脚。
lv_obj_t *chatCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(page, 13, LV_PART_MAIN);      // 预览 .page padding 13px 15px
  lv_obj_set_style_pad_hor(page, 15, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(page, 8, LV_PART_MAIN);       // .chat-page gap 8px
  chatPage = page;

  // 头部：脸(票03, 40) + 标题列（名 + 状态），横排纵向居中，gap 9
  lv_obj_t *head = lv_obj_create(page);
  lv_obj_remove_style_all(head);
  lv_obj_clear_flag(head, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(head, 9, LV_PART_MAIN);

  chatFaceObj = faceCreate(head, 40);                    // 票03 表情脸（40px）

  lv_obj_t *title = lv_obj_create(head);
  lv_obj_remove_style_all(title);
  lv_obj_clear_flag(title, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(title, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(title, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(title, 3, LV_PART_MAIN);

  chatNameLbl = lv_label_create(title);
  lv_obj_set_style_text_font(chatNameLbl, &lv_font_noto_sc_14, LV_PART_MAIN);  // 预览 13px→就近 14
  lv_obj_set_style_text_color(chatNameLbl, lv565(CHAT_NAME), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(chatNameLbl, 1, LV_PART_MAIN);
  lv_label_set_text(chatNameLbl, "小智");

  chatStateLbl = lv_label_create(title);
  lv_obj_set_style_text_font(chatStateLbl, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(chatStateLbl, lv565(CHAT_STATE), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(chatStateLbl, 1, LV_PART_MAIN);
  lv_label_set_text(chatStateLbl, "");

  // 字幕区：flex 列 + grow 撑满余高 + 底部对齐（justify flex-end）+ 行距 5，超出裁剪
  chatLinesBox = lv_obj_create(page);
  lv_obj_remove_style_all(chatLinesBox);
  lv_obj_clear_flag(chatLinesBox, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_width(chatLinesBox, LV_PCT(100));
  lv_obj_set_flex_grow(chatLinesBox, 1);
  lv_obj_set_flex_flow(chatLinesBox, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(chatLinesBox, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(chatLinesBox, 5, LV_PART_MAIN);

  // 页脚：date · time（ASCII，montserrat_10，居中）。字幕区 grow 已把它顶到底部。
  chatFootLbl = lv_label_create(page);
  lv_obj_set_style_text_font(chatFootLbl, &lv_font_montserrat_10, LV_PART_MAIN);
  lv_obj_set_style_text_color(chatFootLbl, lv565(FOOT_TIME), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(chatFootLbl, 1, LV_PART_MAIN);
  lv_obj_set_width(chatFootLbl, LV_PCT(100));
  lv_obj_set_style_text_align(chatFootLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_label_set_text(chatFootLbl, "");

  chatLineCnt = -1;   // 强制首帧重建行
  return page;
}

// 收帧刷新对话页：脸 mood + 中文状态 + 字幕行（底部对齐）+ 页脚。
void chatUpdate(JsonObjectConst chat, const char *footDate, const char *footTime) {
  if (!chatPage) return;
  String st = chat["state"] | "listening";
  faceUpdate(chatFaceObj, chatMoodFor(st), /*working=*/true, CHATC, animFrame);
  lv_label_set_text(chatStateLbl, chatLabelFor(st));

  JsonArrayConst lines = chat["lines"];
  int n = lines.size();
  if (n != chatLineCnt) { chatRebuildLines(n); chatLineCnt = n; }
  bool blink = (animFrame % 2 == 0);           // 按帧奇偶闪烁末行光标（约 1Hz）
  for (int i = 0; i < n; i++) {
    lv_obj_t *l = lv_obj_get_child(chatLinesBox, i);
    if (!l) continue;
    JsonObjectConst ln = lines[i];
    const char *role = ln["role"] | "assistant";
    const char *text = ln["text"] | "";
    bool last = (i == n - 1);
    lv_label_set_text(l, chatLineMarkup(role, text, last && blink).c_str());
  }

  String foot(footDate ? footDate : "");
  if (foot.length() && footTime && strlen(footTime)) foot += " \xC2\xB7 ";  // “ · ”
  if (footTime) foot += footTime;
  lv_label_set_text(chatFootLbl, foot.c_str());
}

// 验收演示（默认关）：把 CHAT_DEMO 置 1 重刷，喂一帧 chat 测试数据，真机屏应见——
// 小智青色发光表情头 + 「小智」名 + 中文状态 + 多行你/智中文字幕 + 末行闪烁光标。
#ifndef CHAT_DEMO
#define CHAT_DEMO 0
#endif
#if CHAT_DEMO
void chatDemo(lv_obj_t *parent) {
  chatCreate(parent);
  StaticJsonDocument<512> doc;
  doc["state"] = "speaking";
  JsonArray lines = doc.createNestedArray("lines");
  JsonObject a = lines.createNestedObject(); a["role"] = "user";      a["text"] = "今天天气怎么样？";
  JsonObject b = lines.createNestedObject(); b["role"] = "assistant"; b["text"] = "深圳多云，现在 31 度，今天 26 到 33 度。";
  JsonObject c = lines.createNestedObject(); c["role"] = "user";      c["text"] = "Claude 干完了吗？";
  JsonObject d = lines.createNestedObject(); d["role"] = "assistant"; d["text"] = "还在跑，上下文用了 62%，两个会话都在工作中。";
  chatUpdate(doc.as<JsonObjectConst>(), "07-16 WED", "14:32");
}
#endif

// ========================================================================
// 中文字库验收演示（票 05 · 默认关）：把 CNFONT_DEMO 置 1 重刷，真机屏上应看到
// 下列每一行都是真中文、无豆腐块；覆盖固定文案 + daemon 已推动态字段（日期/城市/
// 天气/横幅）的字符。字体见 src/fonts/lv_font_noto_sc_12.c / _14.c（GB2312 全集）。
// ========================================================================
#ifndef CNFONT_DEMO
#define CNFONT_DEMO 0
#endif
#if CNFONT_DEMO
static void cnLine(lv_obj_t *col, const lv_font_t *font, const char *txt) {
  lv_obj_t *l = lv_label_create(col);
  lv_obj_set_style_text_font(l, font, LV_PART_MAIN);
  lv_obj_set_style_text_color(l, lv_color_hex(0xcfd8e6), LV_PART_MAIN);
  lv_label_set_text(l, txt);
}
void cnFontDemo(lv_obj_t *parent) {
  lv_obj_t *col = lv_obj_create(parent);
  lv_obj_remove_style_all(col);
  lv_obj_set_size(col, 320, 240);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(col, 4, LV_PART_MAIN);
  // 14px 档：验收串 + 时钟页日期/天气
  cnLine(col, &lv_font_noto_sc_14, "内存 · 深圳 · 多云 · 周三");
  cnLine(col, &lv_font_noto_sc_14, "2026年7月16日 周三 · 31°（26°~33°）");
  cnLine(col, &lv_font_noto_sc_14, "电量 18%，请充电");
  // 12px 档：对话页/系统页小字
  cnLine(col, &lv_font_noto_sc_12, "小智 · 回答中 · 聆听中 · 思考中");
  cnLine(col, &lv_font_noto_sc_12, "你 今天天气怎么样？");
  cnLine(col, &lv_font_noto_sc_12, "智 还在跑，上下文用了 62%");
  cnLine(col, &lv_font_noto_sc_12, "你好！程序员节快乐");
}
#endif

// ========================================================================
// LVGL 覆盖层（工单 09 · 对应预览 .banner / .moon / .screen.night）
// 凌驾于所有页面之上的三样覆盖层，统一挂在 lv_layer_top()——LVGL 的顶层，永远压在
// 活动屏的常规子级之上（对应预览 .banner z-index:5 / .moon z-index:6，无需 move_foreground）。
// - 电量横幅：顶部满宽横条，warn 红底 DANGER 每 550ms 满亮/暗(35%)切换（近似预览
//   @keyframes blink 1.1s steps(1)）、ok 绿底 GOOD 恒亮；文案取 daemon alert.text 中文
//   （电量 N%，请充电 / 已充满，请拔充电器，票 05 Noto Sans SC 字库）；无 alert 收起。
// - 夜间月牙：brightness<100 时右上角画月牙（canvas 亮盘+偏移暗盘挖出，照搬立即模式
//   drawMoon 的双 fillCircle，纯绘图无中文）。
// - 夜间背光：brightness → BLK 引脚 PWM（backlightSet 已有），在收帧更新里调用。
//   预览的 filter:brightness(.3) 在真机由 PWM 硬件降背光实现，不需软件滤镜。
//   overlaysCreate() 建控件一次，overlaysUpdate(alert, brightness) 收帧刷新。
// ========================================================================
static const uint16_t MOON_C = C565(0x94, 0x8a, 0x72);  // 月牙亮盘色（照搬 drawMoon）
static const int      MOON_S = 12;                       // 月牙 canvas 边长
static const uint16_t BANNER_WARN_FG = C565(0x1a, 0x00, 0x02);  // 预览 .banner.warn color
static const uint16_t BANNER_OK_FG   = C565(0x04, 0x22, 0x0f);  // 预览 .banner.good color

lv_obj_t   *bannerLbl  = nullptr;    // 电量横幅（lv_layer_top，压所有页）
lv_obj_t   *moonCv     = nullptr;    // 夜间月牙 canvas
lv_timer_t *bannerBlink = nullptr;   // warn 闪烁定时器
bool        bannerWarn = false;      // 当前横幅是否 warn（驱动闪烁；ok/收起时停闪）
bool        blinkDim   = false;      // 闪烁相位

// warn 横幅闪烁：每 550ms（半个 1.1s 周期）在满亮/暗(35%)间切换 bg+text 不透明度，
// 近似预览 @keyframes blink 50%{opacity:.35} 的 steps(1) 硬切。非 warn 时空转。
static void bannerBlinkCb(lv_timer_t *) {
  if (!bannerLbl || !bannerWarn) return;
  blinkDim = !blinkDim;
  lv_opa_t o = blinkDim ? (lv_opa_t)(LV_OPA_COVER * 35 / 100) : LV_OPA_COVER;
  lv_obj_set_style_bg_opa(bannerLbl, o, LV_PART_MAIN);
  lv_obj_set_style_text_opa(bannerLbl, o, LV_PART_MAIN);
}

// 建三样覆盖层（一次）：横幅 + 月牙挂 lv_layer_top()，初始均收起；建 warn 闪烁定时器。
void overlaysCreate() {
  lv_obj_t *top = lv_layer_top();
  lv_obj_clear_flag(top, LV_OBJ_FLAG_SCROLLABLE);

  // 电量横幅：顶部满宽横条，居中中文（11px→Noto 12 档），默认隐藏（无 alert 收起）。
  bannerLbl = lv_label_create(top);
  lv_obj_set_width(bannerLbl, LV_PCT(100));
  lv_obj_set_style_text_font(bannerLbl, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_align(bannerLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(bannerLbl, 1, LV_PART_MAIN);   // letter-spacing .05em
  lv_obj_set_style_bg_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(bannerLbl, 5, LV_PART_MAIN);             // padding 5px 0
  lv_obj_set_style_pad_hor(bannerLbl, 0, LV_PART_MAIN);
  lv_obj_align(bannerLbl, LV_ALIGN_TOP_MID, 0, 0);
  lv_obj_add_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN);

  // 夜间月牙：右上角小 canvas（top:4 right:7），亮盘 + 偏移暗盘挖出月牙，默认隐藏。
  moonCv = lv_canvas_create(top);
  lv_obj_remove_style_all(moonCv);
  size_t mb = LV_CANVAS_BUF_SIZE_TRUE_COLOR_ALPHA(MOON_S, MOON_S);
  lv_color_t *buf = (lv_color_t *)heap_caps_malloc(mb, MALLOC_CAP_SPIRAM);
  if (!buf) buf = (lv_color_t *)heap_caps_malloc(mb, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (buf) {
    lv_canvas_set_buffer(moonCv, buf, MOON_S, MOON_S, LV_IMG_CF_TRUE_COLOR_ALPHA);
    lv_canvas_fill_bg(moonCv, lv_color_black(), LV_OPA_TRANSP);     // 框外透明露页面
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE; d.bg_opa = LV_OPA_COVER;
    d.bg_color = lv565(MOON_C);
    lv_canvas_draw_rect(moonCv, 1, 1, 10, 10, &d);                  // 亮盘（r≈5）
    d.bg_color = lv565(SCREEN_BG);
    lv_canvas_draw_rect(moonCv, 3, 0, 10, 10, &d);                  // 偏移暗盘挖出月牙
  }
  lv_obj_align(moonCv, LV_ALIGN_TOP_RIGHT, -7, 4);
  lv_obj_add_flag(moonCv, LV_OBJ_FLAG_HIDDEN);

  bannerBlink = lv_timer_create(bannerBlinkCb, 550, nullptr);       // 1.1s 周期两相
}

// 收帧刷新覆盖层：横幅文案/配色/收展 + 月牙显隐 + 背光 PWM。
// alert：daemon 的 frame["alert"]（null=无告警；{level:"warn"|"ok", text:中文}）。
void overlaysUpdate(JsonObjectConst alert, int brightness) {
  // 1) 电量横幅
  if (bannerLbl) {
    if (alert.isNull()) {                          // 无 alert：收起 + 停闪
      lv_obj_add_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN);
      bannerWarn = false;
    } else {
      bool warn = String(alert["level"] | "") == "warn";
      bannerWarn = warn;
      lv_obj_set_style_bg_color(bannerLbl, lv565(warn ? DANGER : GOOD), LV_PART_MAIN);
      lv_obj_set_style_text_color(bannerLbl, lv565(warn ? BANNER_WARN_FG : BANNER_OK_FG), LV_PART_MAIN);
      lv_label_set_text(bannerLbl, alert["text"] | "");
      // 复位满亮：warn 相位交给 bannerBlinkCb，ok 恒亮。
      blinkDim = false;
      lv_obj_set_style_bg_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_style_text_opa(bannerLbl, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_clear_flag(bannerLbl, LV_OBJ_FLAG_HIDDEN);
      lv_obj_align(bannerLbl, LV_ALIGN_TOP_MID, 0, 0);
    }
  }
  // 2) 夜间月牙：brightness<100 才显示
  if (moonCv) {
    if (brightness < 100) lv_obj_clear_flag(moonCv, LV_OBJ_FLAG_HIDDEN);
    else                  lv_obj_add_flag(moonCv, LV_OBJ_FLAG_HIDDEN);
  }
  // 3) 夜间背光：brightness → BLK 引脚 PWM（真机硬件降背光，替代预览软件滤镜）
  backlightSet(brightness);
}

// 验收演示（默认关）：把 OVERLAYS_DEMO 置 1 重刷，真机屏上应看到——顶部红底中文横幅
// “电量 18%，请充电”每 ~0.55s 明暗闪烁 + 右上角月牙 + 背光降至 25%。改 level/text/
// brightness（如 "ok"/"已充满，请拔充电器"/100）即可验另两种 alert 与白天无月牙态。
#ifndef OVERLAYS_DEMO
#define OVERLAYS_DEMO 0
#endif
#if OVERLAYS_DEMO
void overlaysDemo() {
  JsonDocument doc;
  JsonObject a = doc.to<JsonObject>();
  a["level"] = "warn";
  a["text"]  = "\xE7\x94\xB5\xE9\x87\x8F 18%\xEF\xBC\x8C\xE8\xAF\xB7\xE5\x85\x85\xE7\x94\xB5";  // 电量 18%，请充电
  overlaysUpdate(a, 25);   // JsonObject → JsonObjectConst 隐式转换；warn 红闪 + 月牙 + 降背光
}
#endif

// ========================================================================
// 总览页（立即模式 · 参照保留）：田字格（1 整屏 / 2 对切 / 3~4 田字格）
// ========================================================================

// 单格尺寸档（对应预览 .c1/.c2/.c3 的字号/元件尺寸）
struct TileSpec {
  int face, nameFont, modelFont, segW, segH, segGap, nSeg, pctFont, badgeFont, gap;
};
static const TileSpec TS1 = {62, 4, 2, 6, 13, 2, 10, 2, 2, 6};
static const TileSpec TS2 = {36, 2, 1, 5, 10, 2, 8,  2, 1, 6};
static const TileSpec TS3 = {24, 1, 1, 4, 7,  1, 5,  1, 1, 3};

void drawTile(int x, int y, int w, int h, const TileSpec &sp, JsonObject t) {
  const char *id = t["id"] | "?";
  const char *status = t["status"] | "idle";
  const char *model = t["model"] | "";
  const char *mood = t["mood"] | "sleep";
  int ctx = t["context_pct"] | 0;
  int sessions = t["sessions"] | 1;
  bool working = String(status) == "working";
  bool err = String(mood) == "error";
  uint16_t brand = brandColor(id);

  gfx->fillRect(x, y, w, h, TILE_BG);
  // 工作格：品牌色内边框（近似预览的发光边框）
  if (working) {
    gfx->drawRoundRect(x + 2, y + 2, w - 4, h - 4, 8, brand);
    gfx->drawRoundRect(x + 3, y + 3, w - 6, h - 6, 7, brand);
  }

  uint16_t faceC = err ? DANGER : (working ? brand : FACE_IDLE);
  uint16_t faceB = err ? DANGER : (working ? brand : FACE_BORDER);

  // 垂直堆叠居中：脸 / 名 / 模型 / 上下文条
  int nameH = gfx->fontHeight(sp.nameFont);
  int modelH = gfx->fontHeight(sp.modelFont);
  int pctH = gfx->fontHeight(sp.pctFont);
  int ctxH = max(sp.segH, pctH);
  int total = sp.face + sp.gap + nameH + sp.gap + modelH + sp.gap + ctxH;
  int top = y + (h - total) / 2;
  if (top < y + 3) top = y + 3;
  int cx = x + w / 2;

  drawFaceBox(gfx, cx - sp.face / 2, top, sp.face, mood, faceC, faceB, working, animFrame);

  // 工具名（大写）
  String name(id); name.toUpperCase();
  int nameY = top + sp.face + sp.gap;
  gfx->setTextDatum(TC_DATUM);
  gfx->setTextColor(working ? NAME_ON : NAME_IDLE, TILE_BG);
  gfx->drawString(name, cx, nameY, sp.nameFont);

  // 模型名（超长截断）
  int modelY = nameY + nameH + sp.gap;
  String mdl(model);
  while (mdl.length() > 3 && gfx->textWidth(mdl, sp.modelFont) > w - 10)
    mdl.remove(mdl.length() - 1);
  gfx->setTextColor(working ? MODEL_ON : MODEL_IDLE, TILE_BG);
  gfx->drawString(mdl, cx, modelY, sp.modelFont);

  // 上下文行：LED 条 + 百分比，作为一组水平居中
  int ctxY = modelY + modelH + sp.gap;
  bool hot = ctx >= 80;
  int onN = (int)lround(ctx / 100.0 * sp.nSeg);
  int barW = sp.nSeg * (sp.segW + sp.segGap) - sp.segGap;
  String pctStr = String(ctx) + "%";
  int pctW = gfx->textWidth(pctStr, sp.pctFont);
  int groupW = barW + 6 + pctW;
  int gx = cx - groupW / 2;
  drawLedBar(gfx, gx, ctxY + (ctxH - sp.segH) / 2, sp.segW, sp.segH, sp.segGap,
             sp.nSeg, onN, brand, hot);
  gfx->setTextDatum(ML_DATUM);
  gfx->setTextColor(hot ? DANGER : PCT_C, TILE_BG);
  gfx->drawString(pctStr, gx + barW + 6, ctxY + ctxH / 2, sp.pctFont);

  // 多会话角标 ×N（右上角）
  if (sessions > 1) {
    gfx->setTextDatum(TR_DATUM);
    gfx->setTextColor(BADGE_C, TILE_BG);
    gfx->drawString("x" + String(sessions), x + w - 5, y + 5, sp.badgeFont);
  }
}

// 空格（第 4 格无工具）：斜向暗纹（对应 .tile-card.empty 的 45° 条纹）
void drawEmptyTile(int x, int y, int w, int h) {
  gfx->fillRect(x, y, w, h, TILE_BG);
  uint16_t hatch = C565(0x12, 0x14, 0x1a);
  for (int d = -h; d < w; d += 13)
    gfx->drawLine(x + d, y + h, x + d + h, y, hatch);
}

void ovFoot() {
  const char *da = frame["date_ascii"] | "";
  const char *tm = frame["time"] | "";
  String foot = String(da);
  if (strlen(da) && strlen(tm)) foot += "  ";
  foot += tm;
  if (foot.length() == 0) return;
  int tw = gfx->textWidth(foot, 1);
  int W = gfx->width();
  int pillW = tw + 14, px = (W - pillW) / 2, py = gfx->height() - 15;
  gfx->fillRoundRect(px, py, pillW, 12, 3, FOOT_BG);
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(FOOT_C, FOOT_BG);
  gfx->drawString(foot, W / 2, py + 6, 1);
}

void pageOverview() {
  JsonArray tools = frame["tools"].as<JsonArray>();
  int n = tools.size();
  int W = gfx->width(), H = gfx->height();

  if (n <= 0) {
    gfx->setTextDatum(MC_DATUM);
    gfx->setTextColor(FACE_IDLE, SCREEN_BG);
    gfx->drawString("NO AI RUNNING", W / 2, H / 2, 4);
  } else if (n == 1) {
    drawTile(0, 0, W, H, TS1, tools[0]);
  } else if (n == 2) {
    drawTile(0, 0, W / 2, H, TS2, tools[0]);
    drawTile(W / 2, 0, W - W / 2, H, TS2, tools[1]);
    gfx->drawFastVLine(W / 2, 0, H, GRID_SEP);       // 1px 分隔线
  } else {  // 3~4：2×2 田字格，第 4 格空则画暗纹
    int cw = W / 2, ch = H / 2;
    for (int i = 0; i < 4; i++) {
      int tx = (i % 2) * cw, ty = (i / 2) * ch;
      int tw = (i % 2) ? W - cw : cw, th = (i / 2) ? H - ch : ch;
      if (i < n) drawTile(tx, ty, tw, th, TS3, tools[i]);
      else       drawEmptyTile(tx, ty, tw, th);
    }
    gfx->drawFastVLine(cw, 0, H, GRID_SEP);
    gfx->drawFastHLine(0, ch, W, GRID_SEP);
  }
  ovFoot();
}

// ========================================================================
// 时钟页：琥珀色 LED 数码钟（date + 大字时间 + 天气行）
// ========================================================================
void pageClock() {
  int W = gfx->width(), H = gfx->height();
  gfx->setTextDatum(MC_DATUM);

  // 日期（ASCII）
  gfx->setTextColor(CLK_DATE, SCREEN_BG);
  gfx->drawString(String(frame["date_ascii"] | ""), W / 2, H / 2 - 60, 2);

  // 大字时间：Font7 七段数码管质感，琥珀色
  gfx->setTextColor(AMBER, SCREEN_BG);
  gfx->drawString(String(frame["time"] | "--:--"), W / 2, H / 2 - 8, 7);

  // 天气：中文城市/现象无字库，显示温度数字（--现象/城市待中文字库）
  JsonObject w = frame["weather"].as<JsonObject>();
  if (!w.isNull()) {
    int temp = w["temp"] | 0, tmin = w["tmin"] | 0, tmax = w["tmax"] | 0;
    gfx->setTextColor(CLK_WX_B, SCREEN_BG);
    gfx->drawString(String(temp) + "C", W / 2, H / 2 + 44, 4);
    gfx->setTextColor(CLK_WX, SCREEN_BG);
    gfx->drawString(String(tmin) + "~" + String(tmax) + "C", W / 2, H / 2 + 74, 2);
  }
}

// ========================================================================
// 系统页：CPU / MEM 双大数值 + 分段条 + 网速/电量副行 + 页脚时间
// ========================================================================
void fmtSpeed(float kbps, char *buf, size_t n) {
  if (kbps >= 1024.0f) snprintf(buf, n, "%.1fM/s", kbps / 1024.0f);
  else                 snprintf(buf, n, "%.0fK/s", kbps);
}

// 一个大数值卡片（居中列）：数字 + %，下面 6 段小条，再下面标签
void drawStat(int cx, int topY, int val, uint16_t sc, const char *label) {
  char num[8]; snprintf(num, sizeof(num), "%d", val);
  gfx->setTextDatum(TC_DATUM);
  gfx->setTextColor(sc, SCREEN_BG);
  int nw = gfx->textWidth(num, 4);
  gfx->drawString(num, cx - 5, topY, 4);          // 数字
  gfx->setTextColor(sc, SCREEN_BG);
  gfx->setTextDatum(TL_DATUM);
  gfx->drawString("%", cx - 5 + nw / 2 + 2, topY + 8, 2);  // 小 %
  // 6 段条
  int onN = (int)lround(val / 100.0 * 6);
  int barW = 6 * (7 + 2) - 2;
  drawLedBar(gfx, cx - barW / 2, topY + 34, 7, 5, 2, 6, onN, sc, false);
  // 标签
  gfx->setTextDatum(TC_DATUM);
  gfx->setTextColor(STAT_LABEL, SCREEN_BG);
  gfx->drawString(label, cx, topY + 44, 1);
}

void pageSystem() {
  int W = gfx->width(), H = gfx->height();
  JsonObject s = frame["system"].as<JsonObject>();
  if (s.isNull()) {
    gfx->setTextDatum(MC_DATUM);
    gfx->setTextColor(FACE_IDLE, SCREEN_BG);
    gfx->drawString("NO SYSTEM DATA", W / 2, H / 2, 4);
    return;
  }
  int cpu = s["cpu"] | 0, mem = s["mem"] | 0;
  int topY = 44;
  drawStat(W / 2 - 78, topY, cpu, CPU_C, "CPU");
  drawStat(W / 2 + 78, topY, mem, MEM_C, "MEM");
  gfx->drawFastVLine(W / 2, topY + 3, 56, DIVIDER);  // 中间分隔线

  // 副行：↓速 · ↑速 · 电量图标 pct
  int subY = 150;
  char dn[16], up[16];
  fmtSpeed(s["down_kbps"] | 0.0f, dn, sizeof(dn));
  fmtSpeed(s["up_kbps"] | 0.0f, up, sizeof(up));
  gfx->setTextDatum(ML_DATUM);
  int x = 26;
  // 下箭头
  gfx->fillTriangle(x - 4, subY - 3, x + 4, subY - 3, x, subY + 4, SYS_SUB);
  gfx->setTextColor(SYS_SUB_B, SCREEN_BG);
  gfx->drawString(dn, x + 8, subY, 2); x += 8 + gfx->textWidth(dn, 2) + 12;
  gfx->setTextColor(SYS_DOT, SCREEN_BG); gfx->drawString(".", x, subY, 2); x += 8;
  // 上箭头
  gfx->fillTriangle(x - 4, subY + 4, x + 4, subY + 4, x, subY - 3, SYS_SUB);
  gfx->setTextColor(SYS_SUB_B, SCREEN_BG);
  gfx->drawString(up, x + 8, subY, 2); x += 8 + gfx->textWidth(up, 2) + 12;

  JsonObject bat = s["battery"].as<JsonObject>();
  if (!bat.isNull()) {
    int pct = bat["pct"] | 0;
    // 电量壳 22×11 + 正极凸点
    int bx = x, by = subY - 5;
    gfx->drawRect(bx, by, 22, 11, BATT_BD);
    gfx->fillRect(bx + 22, by + 3, 2, 5, BATT_BD);
    int fw = (int)((22 - 4) * constrain(pct, 0, 100) / 100.0);
    gfx->fillRect(bx + 2, by + 2, fw, 7, GOOD);
    gfx->setTextColor(SYS_SUB_B, SCREEN_BG);
    gfx->drawString(String(pct) + "%", bx + 28, subY, 2);
  }

  // 页脚时间
  const char *da = frame["date_ascii"] | "";
  const char *tm = frame["time"] | "";
  gfx->setTextDatum(BC_DATUM);
  gfx->setTextColor(FOOT_TIME, SCREEN_BG);
  gfx->drawString(String(da) + "  " + String(tm), W / 2, H - 6, 1);
}

// ========================================================================
// 对话字幕页（A6）：小智三态表情 + 字幕（中文字幕待字库，先显示状态）
// ========================================================================
void pageChat() {
  int W = gfx->width(), H = gfx->height();
  JsonObject c = frame["chat"].as<JsonObject>();
  String st = c["state"] | "listening";
  const char *mood = (st == "thinking") ? "sweat" : "work";

  // 头部：表情框 + 名字 + 状态
  drawFaceBox(gfx, 15, 14, 40, mood, CHATC, CHATC, true, animFrame);
  gfx->setTextDatum(TL_DATUM);
  gfx->setTextColor(CHAT_NAME, SCREEN_BG);
  gfx->drawString("XIAOZHI", 66, 20, 2);
  gfx->setTextColor(CHAT_STATE, SCREEN_BG);
  String label = st; label.toUpperCase();
  gfx->drawString(label, 66, 40, 1);

  // 字幕（中文无字库）：显示行数占位
  int lines = c["lines"].size();
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(MODEL_ON, SCREEN_BG);
  gfx->drawString(String(lines) + " subtitle lines", W / 2, H / 2 + 20, 2);
  gfx->setTextColor(MODEL_IDLE, SCREEN_BG);
  gfx->drawString("(CJK font TODO)", W / 2, H / 2 + 42, 1);

  const char *da = frame["date_ascii"] | "";
  const char *tm = frame["time"] | "";
  gfx->setTextDatum(BC_DATUM);
  gfx->setTextColor(FOOT_TIME, SCREEN_BG);
  gfx->drawString(String(da) + "  " + String(tm), W / 2, H - 6, 1);
}

// ========================================================================
// 屏保页（A10）：星星 + 睡眠机器人 + zZ + 小字时间
// ========================================================================
void pageSaver() {
  int W = gfx->width(), H = gfx->height();
  gfx->setTextDatum(MC_DATUM);
  // 星星（* · *）
  gfx->setTextColor(SAVER_STAR, SCREEN_BG);
  gfx->drawString("*    .    *", W / 2, H / 2 - 40, 2);
  // [-_-] zZ（ASCII，可直接渲染）
  gfx->setTextColor(SAVER_BOT, SCREEN_BG);
  String zz = (animFrame % 4 == 0) ? "" : (animFrame % 4 == 2 ? " zZ" : " z");
  gfx->drawString("[-_-]" + zz, W / 2, H / 2, 4);
  // 时间
  gfx->setTextColor(SAVER_TIME, SCREEN_BG);
  gfx->drawString(String(frame["time"] | "--:--"), W / 2, H / 2 + 40, 4);
}

// ========================================================================
// 电量横幅（A4）：顶部横条，warn 红闪 / ok 绿（中文文案用英文近似）
// ========================================================================
void drawAlert() {
  JsonObject a = frame["alert"].as<JsonObject>();
  if (a.isNull()) return;
  bool warn = String(a["level"] | "") == "warn";
  if (warn && (animFrame % 2 == 1)) return;   // 闪烁：奇数帧不画
  int pct = frame["system"]["battery"]["pct"] | -1;
  uint16_t bg = warn ? DANGER : GOOD;
  int W = gfx->width();
  gfx->fillRect(0, 0, W, 22, bg);
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(warn ? C565(0x1a, 0x00, 0x02) : C565(0x04, 0x22, 0x0f), bg);
  String txt = warn ? ("LOW BATTERY " + String(pct) + "% - CHARGE")
                    : "FULL - UNPLUG CHARGER";
  gfx->drawString(txt, W / 2, 11, 2);
}

// 夜间月牙（brightness<100 时右上角，对应预览 🌙）
void drawMoon() {
  if ((int)(frame["brightness"] | 100) >= 100) return;
  int mx = gfx->width() - 12, my = 9, mr = 5;
  gfx->fillCircle(mx, my, mr, C565(0x94, 0x8a, 0x72));
  gfx->fillCircle(mx + 2, my - 1, mr, SCREEN_BG);   // 挖出月牙
}

// ========================================================================
// 失联画面（A5）：不显示过期数据
// ========================================================================
void pageWaiting(const char *why) {
  clearCanvas();
  int W = gfx->width(), H = gfx->height();
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(AMBER, SCREEN_BG);
  gfx->drawString("AI CUBE", W / 2, 70, 6);
  gfx->setTextColor(FACE_IDLE, SCREEN_BG);
  gfx->drawString(why, W / 2, 130, 4);
  String info = WiFi.isConnected() ? ("WiFi: " + WiFi.localIP().toString())
                                   : "WiFi connecting...";
  int dots = (millis() / 1000) % 4;
  gfx->setTextColor(MODEL_ON, SCREEN_BG);
  gfx->drawString(info + "   " + (dots == 0 ? "." : dots == 1 ? ".." : "..."),
                  W / 2, 170, 2);
  flush();
}

// ========================================================================
// 开机动画（工单 10 · 对应预览 .boot 覆盖层 / BOOT_SEQ / playBoot()）
// 上电本地播放，不依赖 daemon：在 lvglInit 之后建一层铺满屏的 LVGL 覆盖层——
//   logo「AI CUBE」琥珀色宽字距 + 发光 + 缩放入场（transform_zoom 近似预览
//     @keyframes boot-in 的 scale .6→1）；
//   机器人脸走睁眼序列 [-_-]→[•_•]→[◕‿◕]（复用票03 表情脸 48px：
//     sleep 闭眼 → work 睁眼 → work 睁大眼，working 品牌色发光，与预览一致）；
//   末帧中文问候「你好！」（票05 noto_sc_12），节日彩蛋换「1024 程序员节快乐！」。
// 时序照搬预览 playBoot()：脸帧 0/500/1000ms，末帧出问候，约 2.3s 后淡出收起，
// 交回 lvglInit 建立的常规渲染（statusLabel / 后续页面票）。
// ========================================================================

// 节日彩蛋（默认关）：置 1 编译，末帧问候换节日中文文案。真机无 RTC、上电时
// 也未连上 daemon 拿不到日期，故以编译开关近似预览的「彩蛋版」按钮；预览的 🎉
// 等 emoji 不在 noto_sc 字库内（GB2312 全集 + ASCII + 天气补字），故用纯中文。
#ifndef BOOT_EGG
#define BOOT_EGG 0
#endif

// logo 缩放入场 / 覆盖层淡入淡出的 lv_anim 执行回调（分别驱动 transform_zoom 与 opa）
static void bootZoomCb(void *obj, int32_t v) {
  lv_obj_set_style_transform_zoom((lv_obj_t *)obj, v, LV_PART_MAIN);
}
static void bootOpaCb(void *obj, int32_t v) {
  lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)v, LV_PART_MAIN);
}

// boot 期间空转 LVGL：pump lv_timer_handler 驱动动画/刷新，直到自 startMs 起累计到 untilMs。
static void bootPump(uint32_t startMs, uint32_t untilMs) {
  while (millis() - startMs < untilMs) {
    lv_timer_handler();
    delay(5);
  }
}

void playBoot() {
  uint32_t t0 = millis();

  // 覆盖层：铺满屏、深色底 #030405、竖向居中堆叠、gap 9px（预览 .boot）。初始全透明淡入。
  lv_obj_t *ov = lv_obj_create(lv_scr_act());
  lv_obj_remove_style_all(ov);
  lv_obj_set_size(ov, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(ov, lv565(C565(0x03, 0x04, 0x05)), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_flex_flow(ov, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(ov, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(ov, 9, LV_PART_MAIN);
  lv_obj_set_style_opa(ov, LV_OPA_TRANSP, LV_PART_MAIN);

  // logo「AI CUBE」：琥珀色、宽字距（≈.34em）、发光（近似预览 text-shadow），以中心缩放入场。
  lv_obj_t *logo = lv_label_create(ov);
  lv_obj_set_style_text_font(logo, &lv_font_montserrat_20, LV_PART_MAIN);
  lv_obj_set_style_text_color(logo, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(logo, 6, LV_PART_MAIN);
  lv_obj_set_style_shadow_color(logo, lv565(AMBER), LV_PART_MAIN);
  lv_obj_set_style_shadow_width(logo, 10, LV_PART_MAIN);
  lv_obj_set_style_shadow_opa(logo, LV_OPA_70, LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_x(logo, LV_PCT(50), LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_y(logo, LV_PCT(50), LV_PART_MAIN);
  lv_label_set_text(logo, "AI CUBE");

  // 机器人脸（票03，48px；首帧 sleep 闭眼 [-_-]）
  lv_obj_t *face = faceCreate(ov, 48);
  faceUpdate(face, "sleep", false, CLA, 0);

  // 问候（票05 noto_sc_12，预览 .boot-msg 12px #cfd8e6）；预留一行高，避免末帧出文时布局跳动。
  lv_obj_t *msg = lv_label_create(ov);
  lv_obj_set_style_text_font(msg, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(msg, lv565(TEXT_C), LV_PART_MAIN);
  lv_obj_set_height(msg, (lv_coord_t)lv_font_noto_sc_12.line_height);
  lv_label_set_text(msg, "");

  // 覆盖层淡入（≈预览 .boot opacity 0→1 .35s）+ logo 缩放入场（60%→100% .7s ease-out）。
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, ov);
  lv_anim_set_exec_cb(&a, bootOpaCb);
  lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_time(&a, 350);
  lv_anim_start(&a);

  lv_anim_t z;
  lv_anim_init(&z);
  lv_anim_set_var(&z, logo);
  lv_anim_set_exec_cb(&z, bootZoomCb);
  lv_anim_set_values(&z, 154, 256);   // 256 = 100%，154 ≈ 60%
  lv_anim_set_time(&z, 700);
  lv_anim_set_path_cb(&z, lv_anim_path_ease_out);
  lv_anim_start(&z);

  // 睁眼序列：帧 0/500/1000ms（预览 BOOT_SEQ 三帧），末帧出中文问候。
  bootPump(t0, 500);
  faceUpdate(face, "work", true, CLA, 0);   // [•_•] 睁眼：圆眼 + 微笑 + 品牌发光
  bootPump(t0, 1000);
  faceUpdate(face, "work", true, CLA, 3);   // [◕‿◕] 睁大眼 + 微笑
  lv_label_set_text(msg, BOOT_EGG ? "1024 程序员节快乐！" : "你好！");

  // 停留到 ~2.3s 后淡出收起（近似预览移除 .play 的 opacity 过渡），露出常规画面。
  bootPump(t0, 2300);
  lv_anim_t fo;
  lv_anim_init(&fo);
  lv_anim_set_var(&fo, ov);
  lv_anim_set_exec_cb(&fo, bootOpaCb);
  lv_anim_set_values(&fo, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_time(&fo, 300);
  lv_anim_start(&fo);
  bootPump(t0, 2600);

  // 收尾：faceCreate 用 heap_caps_malloc 手工分配的 canvas 缓冲不归 LVGL 管，
  // 删覆盖层前先取出指针，删完手动释放，避免这块（~48×48×4B）随开机一次性泄漏。
  lv_img_dsc_t *fdsc = lv_canvas_get_img(face);
  void *fbuf = (fdsc && fdsc->data) ? (void *)fdsc->data : nullptr;
  lv_obj_del(ov);
  if (fbuf) heap_caps_free(fbuf);
  lv_timer_handler();   // 立即让常规画面（statusLabel/页面）显现
}

// ========================================================================
void renderFrame() {
  animFrame++;
  clearCanvas(SCREEN_BG);
  String page = frame["page"] | "overview";
  if      (page == "clock")  pageClock();
  else if (page == "system") pageSystem();
  else if (page == "saver")  pageSaver();
  else if (page == "chat")   pageChat();
  else                       pageOverview();
  drawAlert();
  drawMoon();
  flush();
  backlightSet(frame["brightness"] | 100);
}

// ---- 网络 ----
void wifiEnsure() {
  if (WiFi.isConnected()) return;
  Serial.printf("[wifi] connecting to %s ...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while (!WiFi.isConnected() && millis() - t0 < 15000) {
    setStatus("WiFi connecting...");
    lv_timer_handler();
    delay(300);
  }
  Serial.printf("[wifi] %s, ip=%s\n",
                WiFi.isConnected() ? "connected" : "TIMEOUT, retrying",
                WiFi.localIP().toString().c_str());
}

// 监听 UDP 广播 "AICUBE1 tcp=8462"，返回是否连上 daemon
bool discoverAndConnect() {
  int len = udp.parsePacket();
  if (len <= 0) return false;
  char buf[64] = {0};
  udp.read(buf, sizeof(buf) - 1);
  if (strncmp(buf, UDP_BEACON_MAGIC, strlen(UDP_BEACON_MAGIC)) != 0) return false;
  const char *p = strstr(buf, "tcp=");
  uint16_t port = p ? atoi(p + 4) : 8462;
  IPAddress ip = udp.remoteIP();
  Serial.printf("[disc] beacon from %s tcp=%u, connecting...\n", ip.toString().c_str(), port);
  tcp.stop();
  if (tcp.connect(ip, port, 3000)) {
    Serial.println("[tcp] connected");
    lineBuf = "";
    return true;
  }
  Serial.println("[tcp] connect failed");
  return false;
}

void pumpTcp() {
  while (tcp.available()) {
    char c = tcp.read();
    if (c == '\n') {
      DeserializationError err = deserializeJson(frame, lineBuf);
      if (!err) {
        hasFrame = true;
        lastFrameMs = millis();
        // 页面票（04/06/07/08/09）落地前，先用占位标签证明「链路通 + LVGL 正常」；
        // 旧的 renderFrame()（立即模式）已停用，屏幕由 LVGL 接管。
        String page = frame["page"] | "overview";
        String tm   = frame["time"] | "";
        setStatus((page + "   " + tm).c_str());
        backlightSet(frame["brightness"] | 100);
      } else {
        Serial.printf("[json] parse error: %s\n", err.c_str());
      }
      lineBuf = "";
    } else if (lineBuf.length() < 8192) {
      lineBuf += c;
    }
  }
}

// LVGL flush 回调：把渲染好的部分缓冲推到 ST7789。
// lv_conf.h 里 LV_COLOR_16_SWAP=0，字节交换放在这里由 pushColors(swap=true) 做。
static void lvFlush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *px) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushColors((uint16_t *)px, w * h, true);
  tft.endWrite();
  lv_disp_flush_ready(drv);
}

// LVGL 接管屏幕：draw buffer 优先落 PSRAM，注册显示驱动，根屏设深色底 + 占位标签。
void lvglInit() {
  lv_init();

  uint32_t bufPixels = tft.width() * LV_DRAW_LINES;
  size_t   bufBytes  = bufPixels * sizeof(lv_color_t);
  lvBuf1 = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM);
  lvBufInPsram = (lvBuf1 != nullptr);
  if (!lvBuf1) lvBuf1 = (lv_color_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_disp_draw_buf_init(&lvDrawBuf, lvBuf1, nullptr, bufPixels);

  lv_disp_drv_init(&lvDispDrv);
  lvDispDrv.hor_res  = tft.width();
  lvDispDrv.ver_res  = tft.height();
  lvDispDrv.flush_cb = lvFlush;
  lvDispDrv.draw_buf = &lvDrawBuf;
  lv_disp_drv_register(&lvDispDrv);

  // 根屏背景 = SCREEN_BG(#050608)，对应预览 .screen 的深色底（点阵网格纹理后续精调）
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x050608), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

  // 地基占位标签：证明 LVGL 已接管并显示链路状态；页面票（04/06/07…）落地后替换
  statusLabel = lv_label_create(scr);
  lv_obj_set_style_text_color(statusLabel, lv_color_hex(0x4b5262), LV_PART_MAIN);
  lv_label_set_text(statusLabel, "LVGL READY");
  lv_obj_center(statusLabel);

#if LEDBAR_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给验收演示条
  ledBarDemo(scr);
#endif
#if FACE_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给四态脸验收演示
  faceDemo(scr);
#endif
#if OVERVIEW_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给总览页验收演示
  overviewDemo(scr);
#endif
#if CHAT_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给对话字幕页验收演示
  chatDemo(scr);
#endif
#if SYSTEM_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给系统页验收演示
  systemDemo(scr);
#endif
#if CNFONT_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给中文字库验收演示
  cnFontDemo(scr);
#endif
#if CLOCK_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给时钟页验收演示
  clockDemo(scr);
#endif
#if SAVER_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给屏保页验收演示
  saverDemo(scr);
#endif
#if OVERLAYS_DEMO
  lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);  // 让位给覆盖层验收演示
  overlaysCreate();                                  // 横幅 + 月牙挂 lv_layer_top()
  overlaysDemo();
#endif
  // 中文字库（票05）到位提示：两档 Noto Sans SC（GB2312 全集，bpp=2）。
  // 这句无条件引用两字体的 line_height，也顺带把字库钉进固件（否则 --gc-sections
  // 会因页面票 06-10 尚未引用而丢弃它们）——字库自本票起常驻，约 +747KB Flash。
  Serial.printf("[cnfont] noto_sc loaded: 12px lh=%d, 14px lh=%d\n",
                (int)lv_font_noto_sc_12.line_height, (int)lv_font_noto_sc_14.line_height);

  Serial.printf("[lvgl] draw buffer %u px (%u B) in %s; free heap=%u psram=%u\n",
                bufPixels, (unsigned)bufBytes, lvBufInPsram ? "PSRAM" : "INTERNAL",
                ESP.getFreeHeap(), ESP.getFreePsram());
}

// 更新地基占位标签文本（页面票落地前的临时链路状态显示）
void setStatus(const char *txt) {
  if (statusLabel) lv_label_set_text(statusLabel, txt);
}

void setup() {
  Serial.begin(115200);
  delay(2000);  // [DEBUG] 等 USB-CDC 重枚举，确保能抓到开头日志
  Serial.println("\n[boot] AICUBE minimal firmware");
  Serial.printf("[dbg] pins: MOSI=%d SCLK=%d CS=%d DC=%d RST=%d BL=%d\n",
                TFT_MOSI, TFT_SCLK, TFT_CS, TFT_DC, TFT_RST, TFT_BL);
  Serial.flush();

  tft.init();
  tft.setRotation(1);  // 横屏 320×240
  backlightInit();

  lvglInit();          // LVGL 接管屏幕（替代旧的全屏 sprite 立即模式画布）
  playBoot();          // 工单 10 开机动画：LVGL 覆盖层，本地播放，不依赖 daemon
                       // （须在 lvglInit 之后：复用 lv_scr_act/表情脸/中文字库）

  wifiEnsure();
  udp.begin(UDP_BEACON_PORT);
}

void loop() {
  wifiEnsure();
  if (!tcp.connected()) {
    discoverAndConnect();
  } else {
    pumpTcp();
  }
  // 失联 30 秒（或从未收到帧）→ 占位状态提示，不显示过期数据（A5 语义；
  // 页面票落地后改为 LVGL 失联页）
  if (!hasFrame || millis() - lastFrameMs > LINK_TIMEOUT_MS) {
    setStatus(tcp.connected() ? "Waiting for data" : "Waiting for daemon");
    if (hasFrame && millis() - lastFrameMs > LINK_TIMEOUT_MS) hasFrame = false;
  }
  lv_timer_handler();   // 驱动 LVGL 刷新
  delay(5);
}
