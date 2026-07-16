#include <WiFi.h>
#include <ArduinoJson.h>
#include "network.h"
#include "lvgl_setup.h"
#include "router.h"
#include "secrets.h"

WiFiUDP udp;
WiFiClient tcp;
JsonDocument frame;
bool hasFrame = false;
uint32_t lastFrameMs = 0;
String lineBuf;
uint32_t animFrame = 0;

static const uint16_t UDP_BEACON_PORT = 8464;
static const char    *UDP_BEACON_MAGIC = "AICUBE1";

void wifiEnsure() {
  if (WiFi.isConnected()) return;
  Serial.printf("[wifi] connecting to %s ...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while (!WiFi.isConnected() && millis() - t0 < 15000) {
    waitingUpdate();
    lv_timer_handler();
    delay(300);
  }
  Serial.printf("[wifi] %s, ip=%s\n",
                WiFi.isConnected() ? "connected" : "TIMEOUT, retrying",
                WiFi.localIP().toString().c_str());
}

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
        applyFrame();
      } else {
        Serial.printf("[json] parse error: %s\n", err.c_str());
      }
      lineBuf = "";
    } else if (lineBuf.length() < 8192) {
      lineBuf += c;
    }
  }
}
