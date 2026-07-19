#pragma once

#include <Arduino.h>

#include "connection_lifecycle.h"

void connectionStart();
ConnectionPhase connectionPoll(uint32_t nowMs, String &latestFrame);
bool connectionReportFrame(bool valid, uint32_t nowMs);
String connectionIp();
