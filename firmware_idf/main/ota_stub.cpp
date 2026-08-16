#include "ota.h"

// 阶段 4 才搬入真 OTA（ota.cpp）。当前提供 page_ota.cpp / main.cpp 链接所需的
// 符号，全部返回「空闲」状态，保证网络与数据链路能独立编译运行。
OtaPhase otaPhase() { return OtaPhase::Idle; }
int otaProgressPercent() { return 0; }
const char *otaFailReason() { return ""; }

void otaSetUiHook(void (*hook)()) { (void)hook; }
void otaBoot() {}
void otaTick(uint32_t nowMs, bool wifiConnected) { (void)nowMs; (void)wifiConnected; }
void otaOffer(const OtaOffer &offer) { (void)offer; }
