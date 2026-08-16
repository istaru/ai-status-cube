#pragma once

// P1（显示点亮）阶段桩实现。page_ota.cpp 只读 OTA 状态，这里固定返回
// Idle / 0 / ""，让 UI 树脱离网络模块独立编译。P4（OTA 对等）用真实
// ota.cpp 替换本文件，接口与 firmware/src/ota.h 保持一致。

enum class OtaPhase {
  Idle,          // 没在升级
  Downloading,   // 正在下载安装
  Failed,        // 刚失败（回滚后开机会短暂停在这里）
};

static inline OtaPhase otaPhase() { return OtaPhase::Idle; }
static inline int otaProgressPercent() { return 0; }
static inline const char *otaFailReason() { return ""; }
