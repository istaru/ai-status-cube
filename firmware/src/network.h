#pragma once
#include <WiFi.h>
#include <WiFiUdp.h>
#include <ArduinoJson.h>

extern WiFiUDP udp;
extern WiFiClient tcp;
extern JsonDocument frame;
extern bool hasFrame;
extern uint32_t lastFrameMs;
extern String lineBuf;
extern uint32_t animFrame;

void wifiEnsure();
bool discoverAndConnect();
void pumpTcp();
