#pragma once

#include <Arduino.h>

// AP 配网（E1，规格见 .scratch/e1-ap配网/spec.md）。
// 凭据存 NVS（Preferences ns="aicube"），没有时调用方退回 secrets.h。

constexpr char kProvisioningApSsid[] = "AICUBE-SETUP";

// 读 NVS 里保存的凭据；存在返回 true
bool provisioningLoadCredentials(String &ssid, String &pass);

// 上一次配网因 5 分钟无人操作而超时重启 → 本次启动允许退回 secrets.h
// 写死凭据兜底（读取即清除，仅生效一次；断电重新上电后仍是配网优先）
bool provisioningFallbackToHardcoded();

// 请求进入配网（可从任意任务调用：网络任务连不上 3 次 / 长按按钮）
void provisioningRequest();

// 主循环轮询：是否被请求进入配网
bool provisioningRequested();

// 配网门户是否正在运行（网络任务据此暂停 STA 重连）
bool provisioningActive();

// 阻塞运行配网门户：热点 + 强制门户 + 配网页。
// 保存成功或空转 5 分钟后重启，不返回。必须在持有 LVGL 的主循环任务里调用。
[[noreturn]] void provisioningRun();
