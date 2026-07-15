// AI 状态摆件 · 最小验证固件
//
// 目标：硬件到手当天就能刷进去看效果（PLAN.md 阶段三第 1/3/4/5 步的最小集）。
// 流程：开机彩色测试图 → 连 WiFi（硬编码，见 secrets.h）→ 监听 UDP :8464
// 发现 daemon → TCP :8462 收每秒一行的 JSON 状态帧 → 按 page 字段渲染。
//
// 已知取舍（正式版在阶段三收编）：
// - 无中文字库：帧里的中文字段（date/天气描述/横幅文案/字幕）暂以英文或
//   数字近似显示，中文渲染需要 vlw 字库，另行排期；
// - 配网是硬编码 WiFi，AP 配网（E1）后续替换；
// - 机器人表情是极简线条脸，正式位图动画（6-8 帧）等 UI 设计稿。

#include <WiFi.h>
#include <WiFiUdp.h>
#include <TFT_eSPI.h>
#include <ArduinoJson.h>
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

// ---- 品牌色（与 docs/sim_cube_preview.html 的 CSS 变量一致）----
uint16_t brandColor(const char *id) {
  String s(id ? id : "");
  if (s == "claude") return tft.color565(0xff, 0x8a, 0x5c);
  if (s == "codex")  return tft.color565(0x2f, 0xe3, 0xa8);
  if (s == "gemini") return tft.color565(0x6c, 0x9e, 0xff);
  if (s == "grok")   return tft.color565(0xc3, 0xcd, 0xda);
  return TFT_LIGHTGREY;
}

static const uint16_t COL_BG   = 0x0000;
static const uint16_t COL_DIM  = 0x39E7;  // 暗灰
static const uint16_t COL_TEXT = 0xEF7D;  // 近白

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

// ---- 画布收尾：sprite 模式推屏 ----
void flush() {
  if (useSprite) spr.pushSprite(0, 0);
}
void clearCanvas(uint16_t color = COL_BG) {
  if (useSprite) spr.fillSprite(color);
  else tft.fillScreen(color);
}

// ---- 开机彩色测试图（阶段三第 1 步验收：满屏彩色无花屏）----
void showColorTest() {
  uint16_t bars[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_YELLOW, TFT_MAGENTA, TFT_CYAN, TFT_WHITE};
  int w = tft.width() / 7;
  for (int i = 0; i < 7; i++) tft.fillRect(i * w, 0, w, tft.height(), bars[i]);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_BLACK, TFT_WHITE);
  tft.drawString("AICUBE PIXEL TEST", tft.width() / 2, tft.height() / 2, 4);
  delay(2500);
}

// ---- 极简表情（A8 的线条脸近似：work/sleep/sweat/error）----
void drawFace(int cx, int cy, int r, const char *mood, uint16_t color) {
  String m(mood ? mood : "sleep");
  int eyeDx = r / 2, eyeY = cy - r / 4, eyeR = r / 5;
  if (m == "sleep") {  // 闭眼：两条横线
    gfx->drawFastHLine(cx - eyeDx - eyeR, eyeY, eyeR * 2, COL_DIM);
    gfx->drawFastHLine(cx + eyeDx - eyeR, eyeY, eyeR * 2, COL_DIM);
  } else if (m == "error") {  // 皱眉：X 眼
    for (int i = -1; i <= 1; i += 2) {
      int ex = cx + i * eyeDx;
      gfx->drawLine(ex - eyeR, eyeY - eyeR, ex + eyeR, eyeY + eyeR, TFT_RED);
      gfx->drawLine(ex - eyeR, eyeY + eyeR, ex + eyeR, eyeY - eyeR, TFT_RED);
    }
    gfx->drawFastHLine(cx - eyeR, cy + r / 3, eyeR * 2, TFT_RED);  // 扁嘴
  } else {  // work / sweat：圆眼
    gfx->fillCircle(cx - eyeDx, eyeY, eyeR, color);
    gfx->fillCircle(cx + eyeDx, eyeY, eyeR, color);
    gfx->drawFastHLine(cx - eyeR, cy + r / 3, eyeR * 2, color);
    if (m == "sweat")  // 冒汗：右上角一滴
      gfx->fillCircle(cx + r, cy - r / 2, eyeR, TFT_CYAN);
  }
}

// ---- 总览页单格 ----
void drawToolCell(int x, int y, int w, int h, JsonObject t) {
  const char *id = t["id"] | "?";
  const char *status = t["status"] | "idle";
  const char *model = t["model"] | "";
  const char *mood = t["mood"] | "sleep";
  int ctx = t["context_pct"] | -1;
  int sessions = t["sessions"] | 1;
  bool working = String(status) == "working";
  uint16_t brand = brandColor(id);

  // 工作格发光边框（双线近似），空闲格暗边框
  gfx->drawRoundRect(x + 2, y + 2, w - 4, h - 4, 8, working ? brand : COL_DIM);
  if (working) gfx->drawRoundRect(x + 3, y + 3, w - 6, h - 6, 7, brand);

  // 表情脸（格子上半部）
  drawFace(x + w / 2, y + h / 3, min(w, h) / 5, mood, working ? brand : COL_DIM);

  // 工具名 + 多会话角标
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(working ? brand : COL_DIM, COL_BG);
  String name(id);
  name.toUpperCase();
  if (sessions > 1) name += " x" + String(sessions);
  gfx->drawString(name, x + w / 2, y + h - 46, 4);

  // 模型名（超长截断）
  gfx->setTextColor(COL_TEXT, COL_BG);
  String m(model);
  while (m.length() > 3 && gfx->textWidth(m, 2) > w - 16) m.remove(m.length() - 1);
  gfx->drawString(m, x + w / 2, y + h - 26, 2);

  // 上下文进度条（≥80% 变红）
  if (ctx >= 0) {
    int bx = x + 12, bw = w - 24, by = y + h - 14, bh = 6;
    gfx->drawRect(bx, by, bw, bh, COL_DIM);
    uint16_t bc = ctx >= 80 ? TFT_RED : brand;
    gfx->fillRect(bx + 1, by + 1, (bw - 2) * min(ctx, 100) / 100, bh - 2, bc);
    gfx->setTextDatum(MR_DATUM);
    gfx->setTextColor(bc, COL_BG);
    gfx->drawString(String(ctx) + "%", x + w - 14, by - 8, 2);
  }
}

// ---- 各页面 ----
void pageOverview() {
  JsonArray tools = frame["tools"].as<JsonArray>();
  int n = tools.size();
  int W = gfx->width(), H = gfx->height() - 18;  // 底部留时间条
  if (n <= 0) {
    gfx->setTextDatum(MC_DATUM);
    gfx->setTextColor(COL_DIM, COL_BG);
    gfx->drawString("NO AI RUNNING", W / 2, H / 2, 4);
  } else if (n == 1) {
    drawToolCell(0, 0, W, H, tools[0]);
  } else if (n == 2) {
    drawToolCell(0, 0, W / 2, H, tools[0]);
    drawToolCell(W / 2, 0, W / 2, H, tools[1]);
  } else {  // 3~4 个：田字格，第 4 格无内容时画暗色占位
    for (int i = 0; i < 4; i++) {
      int x = (i % 2) * W / 2, y = (i / 2) * H / 2;
      if (i < n) drawToolCell(x, y, W / 2, H / 2, tools[i]);
      else gfx->drawRoundRect(x + 2, y + 2, W / 2 - 4, H / 2 - 4, 8, 0x18C3);
    }
  }
  // 底部小字时间
  gfx->setTextDatum(BC_DATUM);
  gfx->setTextColor(COL_DIM, COL_BG);
  gfx->drawString(frame["time"] | "", W / 2, gfx->height() - 2, 2);
}

void pageClock(bool dim = false) {
  uint16_t main = dim ? COL_DIM : COL_TEXT;
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(main, COL_BG);
  gfx->drawString(frame["time"] | "--:--", gfx->width() / 2, gfx->height() / 2 - 20, 8);
  JsonObject w = frame["weather"].as<JsonObject>();
  if (!w.isNull()) {  // 中文城市名/现象暂不渲染，只显示温度
    String s = String((int)(w["temp"] | 0)) + "C  (" +
               String((int)(w["tmin"] | 0)) + "~" + String((int)(w["tmax"] | 0)) + ")";
    gfx->setTextColor(dim ? COL_DIM : TFT_CYAN, COL_BG);
    gfx->drawString(s, gfx->width() / 2, gfx->height() / 2 + 50, 4);
  }
}

void drawBar(const char *label, float pct, int y, uint16_t color) {
  gfx->setTextDatum(ML_DATUM);
  gfx->setTextColor(COL_TEXT, COL_BG);
  gfx->drawString(label, 16, y + 8, 2);
  gfx->drawRect(70, y, 180, 16, COL_DIM);
  gfx->fillRect(71, y + 1, (int)(178 * constrain(pct, 0.0f, 100.0f) / 100), 14,
                pct >= 80 ? TFT_RED : color);
  gfx->setTextColor(color, COL_BG);
  gfx->drawString(String((int)pct) + "%", 258, y + 8, 2);
}

void pageSystem() {
  JsonObject s = frame["system"].as<JsonObject>();
  gfx->setTextDatum(TC_DATUM);
  gfx->setTextColor(COL_DIM, COL_BG);
  gfx->drawString("SYSTEM", gfx->width() / 2, 12, 4);
  if (s.isNull()) return;
  drawBar("CPU", s["cpu"] | 0.0f, 60, TFT_GREEN);
  drawBar("MEM", s["mem"] | 0.0f, 96, TFT_ORANGE);
  gfx->setTextDatum(ML_DATUM);
  gfx->setTextColor(COL_TEXT, COL_BG);
  gfx->drawString("NET  v " + String((int)(s["down_kbps"] | 0)) + "  ^ " +
                  String((int)(s["up_kbps"] | 0)) + " KB/s", 16, 140, 2);
  JsonObject bat = s["battery"].as<JsonObject>();
  if (!bat.isNull())
    gfx->drawString("BAT  " + String((int)(bat["pct"] | 0)) + "%" +
                    ((bat["plugged"] | false) ? "  (AC)" : ""), 16, 164, 2);
  gfx->setTextDatum(BC_DATUM);
  gfx->setTextColor(COL_DIM, COL_BG);
  gfx->drawString(frame["time"] | "", gfx->width() / 2, gfx->height() - 2, 2);
}

void pageSaver() {  // 呼吸屏保（A10）：睡脸 + 星星 + 小字时间
  drawFace(gfx->width() / 2, gfx->height() / 2 - 20, 24, "sleep", COL_DIM);
  for (int i = 0; i < 12; i++)  // 固定伪随机星星
    gfx->drawPixel((i * 97 + 31) % gfx->width(), (i * 53 + 17) % (gfx->height() - 40), COL_DIM);
  gfx->setTextDatum(BC_DATUM);
  gfx->setTextColor(COL_DIM, COL_BG);
  gfx->drawString(frame["time"] | "", gfx->width() / 2, gfx->height() - 8, 4);
}

void pageChat() {  // 字幕页（A6）占位：中文字幕待字库，先显示对话状态
  JsonObject c = frame["chat"].as<JsonObject>();
  String st = c["state"] | "listening";
  const char *mood = st == "thinking" ? "sweat" : "work";
  drawFace(gfx->width() / 2, 70, 30, mood, TFT_CYAN);
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(TFT_CYAN, COL_BG);
  st.toUpperCase();
  gfx->drawString(st + "...", gfx->width() / 2, 140, 4);
  gfx->setTextColor(COL_DIM, COL_BG);
  gfx->drawString(String((int)c["lines"].size()) + " lines (CJK font TODO)",
                  gfx->width() / 2, 180, 2);
}

// ---- 电量横幅（A4）：文案是中文，先按 level+电量数字用英文渲染 ----
void drawAlert() {
  JsonObject a = frame["alert"].as<JsonObject>();
  if (a.isNull()) return;
  bool warn = String(a["level"] | "") == "warn";
  int pct = frame["system"]["battery"]["pct"] | -1;
  uint16_t bg = warn ? TFT_RED : 0x0560;
  gfx->fillRect(0, 0, gfx->width(), 22, bg);
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(TFT_WHITE, bg);
  String txt = warn ? ("LOW BATTERY " + String(pct) + "% - PLEASE CHARGE")
                    : "BATTERY FULL - UNPLUG CHARGER";
  gfx->drawString(txt, gfx->width() / 2, 11, 2);
}

// ---- 失联画面（A5）：不显示过期数据 ----
void pageWaiting(const char *why) {
  clearCanvas();
  gfx->setTextDatum(MC_DATUM);
  gfx->setTextColor(COL_TEXT, COL_BG);
  gfx->drawString("AICUBE", gfx->width() / 2, 70, 6);
  gfx->setTextColor(COL_DIM, COL_BG);
  gfx->drawString(why, gfx->width() / 2, 130, 4);
  String info = WiFi.isConnected() ? ("WiFi: " + WiFi.localIP().toString())
                                   : "WiFi connecting...";
  gfx->drawString(info + "   " + String((millis() / 1000) % 4 == 0 ? "." :
                  (millis() / 1000) % 4 == 1 ? ".." : "..."), gfx->width() / 2, 170, 2);
  flush();
}

void renderFrame() {
  clearCanvas();
  String page = frame["page"] | "overview";
  if      (page == "clock")  pageClock();
  else if (page == "system") pageSystem();
  else if (page == "saver")  pageSaver();
  else if (page == "chat")   pageChat();
  else                       pageOverview();
  drawAlert();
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
    pageWaiting("WiFi connecting");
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
        renderFrame();
      } else {
        Serial.printf("[json] parse error: %s\n", err.c_str());
      }
      lineBuf = "";
    } else if (lineBuf.length() < 8192) {
      lineBuf += c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n[boot] AICUBE minimal firmware");
  tft.init();
  tft.setRotation(1);  // 横屏 320×240
  backlightInit();
  showColorTest();

  useSprite = spr.createSprite(tft.width(), tft.height()) != nullptr;
  if (useSprite) gfx = &spr;
  Serial.printf("[boot] sprite=%s, free heap=%u, psram=%u\n",
                useSprite ? "on" : "off(direct draw)",
                ESP.getFreeHeap(), ESP.getFreePsram());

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
  // 失联 30 秒（或从未收到帧）→ 等待画面，不显示过期数据（A5）
  if (!hasFrame || millis() - lastFrameMs > LINK_TIMEOUT_MS) {
    static uint32_t lastPaint = 0;
    if (millis() - lastPaint > 500) {
      lastPaint = millis();
      pageWaiting(tcp.connected() ? "Waiting for data" : "Waiting for daemon");
    }
    if (hasFrame && millis() - lastFrameMs > LINK_TIMEOUT_MS) hasFrame = false;
  }
  delay(10);
}
