#pragma once

#include <Arduino.h>

// OTA 在线升级客户端。决策与理由见 docs/adr/0005-OTA在线升级.md。
//
// 生命周期（三个钩子，都在 main.cpp 里调）：
//   otaBoot()      setup() 早期调一次。判定上一次升级成功还是回滚了、维护尝试
//                  计数与黑名单。必须在联网前调——它不依赖网络。
//   otaTick()      loop() 每轮调。管健康检查（连上 WiFi 就 mark valid，超时回滚）
//                  和开机上报。
//   otaOffer()     收到带 firmware 字段的状态帧时调。比对 SHA 决定要不要升。
//
// 状态存在 NVS 命名空间 "aicube-ota" —— 刻意与配网用的命名空间分开，
// 动那个会丢用户已配的 WiFi（见 CONTEXT.md）。

struct OtaOffer {
  const char *sha256 = nullptr;  // 64 位十六进制，daemon 算的 .bin 文件摘要
  const char *version = nullptr; // 人类可读，仅供显示
  uint32_t size = 0;
  uint16_t port = 0;
  const char *path = nullptr;
};

enum class OtaPhase {
  Idle,          // 没在升级
  Downloading,   // 正在下载安装
  Failed,        // 刚失败（回滚后开机会短暂停在这里）
};

// 下载是阻塞的（1.8MB 要几十秒）。注册一个泵，让升级页在这期间还能动。
// 逻辑层不认识 UI：具体画什么由 main.cpp 传进来的函数决定。
void otaSetProgressPump(void (*pump)());

void otaBoot();
void otaTick(uint32_t nowMs, bool wifiConnected);
void otaOffer(const OtaOffer &offer);

OtaPhase otaPhase();
int otaProgressPercent();      // 0-100，仅 Downloading 期间有意义
const char *otaFailReason();   // 中文，仅 Failed 期间有意义
