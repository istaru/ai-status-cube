#pragma once
#include <Arduino.h>
#include <lvgl.h>

// RGB565 构建宏
#define C565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
// uint16 RGB565 → lv_color_t
static inline lv_color_t lv565(uint16_t v) { lv_color_t c; c.full = v; return c; }

// 品牌色
static const uint16_t CLA = C565(0xff, 0x8a, 0x5c);
static const uint16_t COD = C565(0x2f, 0xe3, 0xa8);
static const uint16_t GEM = C565(0x6c, 0x9e, 0xff);
static const uint16_t GRK = C565(0xc3, 0xcd, 0xda);

// 语义色
static const uint16_t DANGER = C565(0xff, 0x4d, 0x5e);
static const uint16_t GOOD   = C565(0x33, 0xe0, 0x7a);
static const uint16_t AMBER  = C565(0xff, 0xb4, 0x54);
static const uint16_t CHATC  = C565(0x7f, 0xd4, 0xff);
static const uint16_t DROP   = C565(0x7f, 0xd4, 0xff);

// 屏幕/总览页
static const uint16_t SCREEN_BG  = C565(0x05, 0x06, 0x08);
static const uint16_t TILE_BG    = C565(0x05, 0x06, 0x08);
static const uint16_t GRID_SEP   = C565(0x1c, 0x20, 0x28);
static const uint16_t FACE_BG    = C565(0x0e, 0x11, 0x18);
static const uint16_t FACE_BORDER= C565(0x22, 0x26, 0x30);
static const uint16_t FACE_IDLE  = C565(0x4b, 0x52, 0x62);
static const uint16_t NAME_IDLE  = C565(0x7d, 0x85, 0x94);
static const uint16_t NAME_ON    = C565(0xf2, 0xf4, 0xf8);
static const uint16_t MODEL_IDLE = C565(0x4c, 0x53, 0x61);
static const uint16_t MODEL_ON   = C565(0x88, 0x91, 0xa1);
static const uint16_t PCT_C      = C565(0x88, 0x91, 0xa1);
static const uint16_t BADGE_C    = C565(0x54, 0x5b, 0x6b);
static const uint16_t LED_OFF    = C565(0x17, 0x1c, 0x26);
static const uint16_t FOOT_C     = C565(0xae, 0xb6, 0xc4);
static const uint16_t FOOT_BG    = C565(0x0b, 0x0d, 0x12);
static const uint16_t TEXT_C     = C565(0xcf, 0xd8, 0xe6);

// 时钟页
static const uint16_t CLK_DATE   = C565(0x6b, 0x72, 0x80);
static const uint16_t CLK_WX     = C565(0x90, 0x96, 0xa3);
static const uint16_t CLK_WX_B   = C565(0xcf, 0xd8, 0xe6);

// 系统页
static const uint16_t CPU_C      = C565(0x7f, 0xa8, 0xff);
static const uint16_t MEM_C      = C565(0xb0, 0x9c, 0xf5);
static const uint16_t STAT_LABEL = C565(0x6b, 0x72, 0x80);
static const uint16_t SYS_SUB    = C565(0x88, 0x91, 0xa1);
static const uint16_t SYS_SUB_B  = C565(0xcf, 0xd8, 0xe6);
static const uint16_t SYS_DOT    = C565(0x3a, 0x41, 0x50);
static const uint16_t BATT_BD    = C565(0x4b, 0x52, 0x66);
static const uint16_t DIVIDER    = C565(0x20, 0x24, 0x2c);
static const uint16_t FOOT_TIME  = C565(0x45, 0x4b, 0x58);

// 屏保页
static const uint16_t SAVER_STAR = C565(0x3a, 0x41, 0x50);
static const uint16_t SAVER_BOT  = C565(0x4b, 0x52, 0x62);
static const uint16_t SAVER_TIME = C565(0x56, 0x5e, 0x6e);

// 聊天页
static const uint16_t CHAT_NAME  = C565(0xf2, 0xf4, 0xf8);
static const uint16_t CHAT_STATE = C565(0x88, 0x91, 0xa1);

// 覆盖层
static const uint16_t MOON_C = C565(0x94, 0x8a, 0x72);
static const uint16_t BANNER_WARN_FG = C565(0x1a, 0x00, 0x02);
static const uint16_t BANNER_OK_FG   = C565(0x04, 0x22, 0x0f);

// 品牌色 → 工具 ID 映射
inline uint16_t brandColor(const char *id) {
  String s(id ? id : "");
  if (s == "claude") return CLA;
  if (s == "codex")  return COD;
  if (s == "gemini") return GEM;
  if (s == "grok")   return GRK;
  return GRK;
}
