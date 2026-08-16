#pragma once

#include <stdint.h>

// daemon 已发布固件的描述（ADR-0005）。状态帧的 firmware 字段解析出来就是它，
// 原样交给 otaOffer()，中间不再手工拆装一遍。
//
// 自带存储而不是留指针：它要跨过 consume() 的返回活下来（那之后 JSON 缓冲连同
// 所有 TextView 都失效），还要跨过开机动画收尾活到真正发起下载那一刻。
//
// 刻意不依赖 Arduino.h——状态帧消费模块的主机端测试要包含这个头文件。
struct OtaOffer {
  char sha256[65] = {};   // 64 位十六进制，daemon 对 .bin 文件整体算的摘要
  char version[33] = {};  // 人类可读，仅供显示与日志
  char path[40] = {};     // HTTP 路径，daemon 不给就是 /firmware.bin
  uint32_t size = 0;
  uint16_t port = 0;

  // 一份 offer 成不成立。解析端与下载端共用这一个判断，免得两边各写一套、
  // 哪天松紧不一致：daemon 改了字段而摆件一边收下一边拒绝，最难查。
  // 注意长度不在这儿兜底——sha256 缓冲正好 64+1，65 位的脏数据拷进来会被截成
  // 看着合法的 64 位，所以长度必须在拷贝之前验，见 state_frame_consumer.cpp。
  bool valid() const {
    if (size == 0 || port == 0) return false;
    for (int i = 0; i < 64; i++) {
      char c = sha256[i];
      bool isHex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
      if (!isHex) return false;
    }
    return sha256[64] == '\0';
  }
};
