#pragma once

#include <Arduino.h>

#include "ota_offer.h"

// OTA 在线升级客户端。决策与理由见 docs/adr/0005-OTA在线升级.md。
//
// 生命周期（三个钩子，都在 main.cpp 里调）：
//   otaBoot()      setup() 早期调一次。判定上一次升级成功还是回滚了、维护尝试
//                  计数与黑名单。必须在联网前调——它不依赖网络。
//   otaTick()      loop() 每轮调。管健康检查（连上 WiFi 就 mark valid，超时回滚）
//                  和开机上报。
//   otaOffer()     发现 daemon 发布了新固件时调。比对 SHA 决定要不要升。
//                  **一旦决定升就阻塞到装完为止（几十秒）**，所以调用它的时机
//                  必须是「屏幕能立刻归升级页所有」的时刻：不能在开机动画的幕布
//                  底下调（幕布挂在 lv_layer_top()，会把升级页整个盖住），也不能
//                  在解析状态帧的回调里顺手调。main.cpp 为此把 offer 先暂存，
//                  等幕布撤掉后再发起，见那边的 serviceOta()。
//
// 状态存在 NVS 命名空间 "aicube-ota" —— 刻意与配网用的命名空间分开，
// 动那个会丢用户已配的 WiFi（见 CONTEXT.md）。

enum class OtaPhase {
  Idle,          // 没在升级
  Downloading,   // 正在下载安装
  Failed,        // 刚失败（回滚后开机会短暂停在这里）
};

// 升级期间屏幕要跟上。ota 在三个时刻同步调它：**刚决定开始下载**（此时进度还是
// 0%，升级页必须就在这一刻接管屏幕，否则整段下载用户什么都看不到）、每推进一格
// 进度、以及下载中途失败落定时。
// 逻辑层不认识 UI：切哪一页、画什么，由 main.cpp 传进来的函数决定。
void otaSetUiHook(void (*hook)());

void otaBoot();
void otaTick(uint32_t nowMs, bool wifiConnected);
void otaOffer(const OtaOffer &offer);

OtaPhase otaPhase();
int otaProgressPercent();      // 0-100，仅 Downloading 期间有意义
const char *otaFailReason();   // 中文，仅 Failed 期间有意义
