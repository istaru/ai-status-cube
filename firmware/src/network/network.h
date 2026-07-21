#pragma once

#include <Arduino.h>

#include "connection_lifecycle.h"

void connectionStart();
ConnectionPhase connectionPoll(uint32_t nowMs, String &latestFrame);
bool connectionReportFrame(bool valid, uint32_t nowMs);
String connectionIp();
// 采集器地址（尚未连上时为 0.0.0.0）。OTA 用它拼下载与上报的 URL，见 ADR-0005
IPAddress connectionDaemonIp();
