#include "wifi_provisioning.h"

#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <lvgl.h>

#include <atomic>

#include "pages/page_id.h"
#include "portal_page.h"
#include "router.h"

namespace {
constexpr char kNvsNamespace[] = "aicube";
constexpr char kNvsKeySsid[] = "ssid";
constexpr char kNvsKeyPass[] = "pass";
constexpr uint32_t kIdleRestartMs = 5 * 60 * 1000;  // 空转 5 分钟重启回 STA 重试
constexpr uint32_t kRestartAfterSaveMs = 1500;      // 留时间把成功响应发回手机
constexpr int kScanMaxNetworks = 15;

std::atomic<bool> requested{false};
std::atomic<bool> active{false};

// 配网超时 → 软重启后允许用一次写死凭据。RTC_NOINIT 内存软重启不清零、
// 断电上电后是随机值（≠魔数），天然保证「配网永远优先」。
constexpr uint32_t kFallbackMagic = 0xA1CBFA11;
RTC_NOINIT_ATTR uint32_t fallbackFlag;

String jsonEscape(const String &in) {
  String out;
  out.reserve(in.length() + 4);
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (static_cast<uint8_t>(c) >= 0x20) out += c;
  }
  return out;
}

// 扫描并生成 JSON：同名 SSID 只留信号最强的一条，按信号从强到弱，上限 15 条
String scanJson() {
  int found = WiFi.scanNetworks();
  int keep[kScanMaxNetworks];
  int kept = 0;
  for (int i = 0; i < found; i++) {
    if (WiFi.SSID(i).length() == 0) continue;
    bool duplicate = false;
    for (int j = 0; j < kept; j++) {
      if (WiFi.SSID(keep[j]) == WiFi.SSID(i)) {
        duplicate = true;
        if (WiFi.RSSI(i) > WiFi.RSSI(keep[j])) keep[j] = i;
        break;
      }
    }
    if (duplicate) continue;
    // 插入排序保持 RSSI 降序；满了就挤掉最弱的
    int pos = kept < kScanMaxNetworks ? kept : kScanMaxNetworks - 1;
    if (pos == kScanMaxNetworks - 1 && kept == kScanMaxNetworks &&
        WiFi.RSSI(i) <= WiFi.RSSI(keep[pos]))
      continue;
    if (kept < kScanMaxNetworks) kept++;
    while (pos > 0 && WiFi.RSSI(i) > WiFi.RSSI(keep[pos - 1])) {
      keep[pos] = keep[pos - 1];
      pos--;
    }
    keep[pos] = i;
  }
  String json = "[";
  for (int j = 0; j < kept; j++) {
    if (j) json += ',';
    json += "{\"ssid\":\"" + jsonEscape(WiFi.SSID(keep[j])) + "\",\"rssi\":" +
            String(WiFi.RSSI(keep[j])) + ",\"secure\":" +
            (WiFi.encryptionType(keep[j]) == WIFI_AUTH_OPEN ? "false" : "true") +
            "}";
  }
  json += "]";
  WiFi.scanDelete();
  return json;
}

void saveCredentials(const String &ssid, const String &pass) {
  Preferences prefs;
  prefs.begin(kNvsNamespace, false);
  prefs.putString(kNvsKeySsid, ssid);
  prefs.putString(kNvsKeyPass, pass);
  prefs.end();
}
}  // namespace

bool provisioningLoadCredentials(String &ssid, String &pass) {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) return false;
  ssid = prefs.getString(kNvsKeySsid, "");
  pass = prefs.getString(kNvsKeyPass, "");
  prefs.end();
  return ssid.length() > 0;
}

void provisioningRequest() { requested = true; }

bool provisioningRequested() { return requested; }

bool provisioningFallbackToHardcoded() {
  if (fallbackFlag != kFallbackMagic) return false;
  fallbackFlag = 0;
  return true;
}

bool provisioningActive() { return active; }

void provisioningRun() {
  active = true;
  Serial.printf("[配网] 进入配网模式，热点 %s\n", kProvisioningApSsid);

  WiFi.disconnect(true);
  // AP+STA：AP 供手机连接，STA 供 /scan 扫描周围网络
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(kProvisioningApSsid);
  IPAddress apIp = WiFi.softAPIP();
  Serial.printf("[配网] 门户地址 http://%s/\n", apIp.toString().c_str());

  DNSServer dns;
  dns.start(53, "*", apIp);  // 全域名解析到自己 → 手机弹强制门户

  WebServer server(80);
  uint32_t savedAt = 0;

  server.on("/", HTTP_GET, [&server]() {
    server.send_P(200, "text/html; charset=utf-8", PORTAL_PAGE);
  });
  server.on("/scan", HTTP_GET, [&server]() {
    server.send(200, "application/json", scanJson());
  });
  server.on("/save", HTTP_POST, [&server, &savedAt]() {
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    if (ssid.length() == 0 || ssid.length() > 32 || pass.length() > 64) {
      server.send(400, "text/plain", "bad ssid/pass");
      return;
    }
    saveCredentials(ssid, pass);
    Serial.printf("[配网] 已保存凭据 SSID=%s，即将重启\n", ssid.c_str());
    server.send(200, "text/plain", "ok");
    savedAt = millis();
  });
  // 其余一切请求（含 Android /generate_204、iOS /hotspot-detect.html 等
  // 联网探测）都 302 回门户首页，触发系统自动弹出配网页
  server.onNotFound([&server, apIp]() {
    server.sendHeader("Location", "http://" + apIp.toString() + "/");
    server.send(302, "text/plain", "");
  });
  server.begin();

  uint32_t enteredAt = millis();
  String info = String(kProvisioningApSsid) + " > " + apIp.toString();
  while (true) {
    dns.processNextRequest();
    server.handleClient();

    showPage(PG_WAIT);
    waitingUpdate("\xE9\x85\x8D\xE7\xBD\x91\xE6\xA8\xA1\xE5\xBC\x8F \xC2\xB7 "
                  "\xE6\x89\x8B\xE6\x9C\xBA\xE8\xBF\x9E\xE7\x83\xAD\xE7\x82\xB9",  // 配网模式 · 手机连热点
                  info.c_str());
    lv_timer_handler();

    uint32_t nowMs = millis();
    if (savedAt != 0 && nowMs - savedAt >= kRestartAfterSaveMs) ESP.restart();
    if (savedAt == 0 && nowMs - enteredAt >= kIdleRestartMs) {
      Serial.println("[配网] 5 分钟无人配网，重启并允许本次退回写死凭据");
      fallbackFlag = kFallbackMagic;
      ESP.restart();
    }
    delay(2);
  }
}
