#pragma once
#include <stdint.h>
#include <string>

#include <lvgl.h>

// RGB565 构建宏
#define C565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
// uint16 RGB565 → lv_color_t。
// 迁移：esp_lcd 面板按 big-endian 收 RGB565，故 LVGL 打开 LV_COLOR_16_SWAP
// （Kconfig CONFIG_LV_COLOR_16_SWAP=y），内存顺序即面板线序，flush 直接
// draw_bitmap。lv565() 在这里做字节交换，C565 常量本身保持真实 RGB565 值。
static inline lv_color_t lv565(uint16_t v) { lv_color_t c; c.full = __builtin_bswap16(v); return c; }

// 品牌色：色相取各 CLI 工具真实的官方/图标色，饱和度与亮度按屏幕可读性调过
// （2026-07-18 排查记录验证过这个亮度级别在暗屏上够显眼，不是照搬官网 hex）。
// 来源——Claude: Anthropic 陶土橙 #D97757；Codex: OpenAI/ChatGPT 经典青绿
// #10A37F；Gemini: Gemini CLI 自己的主题是渐变，取蓝色锚点 #4285F4；
// Grok: 无官方 CLI 配色（collectors/grok.py 未实现），改成接近纯白呼应
// X/xAI 的黑白极简品牌，同 NAME_ON。与 web/cube_preview.html 的
// --claude/--codex/--gemini/--grok 一一对应。
static const uint16_t CLA = C565(0xff, 0x84, 0x5c);
static const uint16_t COD = C565(0x2f, 0xe3, 0xb7);
static const uint16_t GEM = C565(0x6c, 0xa3, 0xff);
static const uint16_t GRK = C565(0xf2, 0xf4, 0xf8);

// 语义色
static const uint16_t DANGER = C565(0xff, 0x4d, 0x5e);
static const uint16_t GOOD   = C565(0x33, 0xe0, 0x7a);
static const uint16_t AMBER  = C565(0xff, 0xb4, 0x54);
static const uint16_t CHATC  = C565(0x7f, 0xd4, 0xff);
static const uint16_t DROP   = C565(0x7f, 0xd4, 0xff);

// 屏幕/总览页
// 底色必须是纯黑：RGB565 只有 5/6/5 位，#050608 这类近黑值会被量化成
// (R5,G6,B5)=(0,1,1)，R 被整个抹掉，屏上看是一层发绿青的脏底。
static const uint16_t SCREEN_BG  = C565(0x00, 0x00, 0x00);
static const uint16_t TILE_BG    = C565(0x00, 0x00, 0x00);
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

// 全局天气状态栏
static const uint16_t CLK_DATE   = C565(0x6b, 0x72, 0x80);
static const uint16_t CLK_WX     = C565(0x90, 0x96, 0xa3);
static const uint16_t CLK_WX_B   = C565(0xcf, 0xd8, 0xe6);

// 全局系统状态栏
static const uint16_t CPU_C      = C565(0x7f, 0xa8, 0xff);
static const uint16_t SYS_SUB    = C565(0x88, 0x91, 0xa1);
static const uint16_t SYS_SUB_B  = C565(0xcf, 0xd8, 0xe6);
// 状态栏正文统一纯白（2026-07-21）：网速/CPU/内存/电量四项彩色区分反而抢戏，
// 且小字号下蓝色系在暗屏上发灰，白色最清楚。仅低电量仍走 DANGER 红。
static const uint16_t SYS_FG     = C565(0xff, 0xff, 0xff);

// 屏保页
static const uint16_t SAVER_STAR = C565(0x3a, 0x41, 0x50);
static const uint16_t SAVER_BOT  = C565(0x4b, 0x52, 0x62);
static const uint16_t SAVER_TIME = C565(0x56, 0x5e, 0x6e);

// 聊天页
static const uint16_t CHAT_NAME  = C565(0xf2, 0xf4, 0xf8);
static const uint16_t CHAT_STATE = C565(0x88, 0x91, 0xa1);

// 覆盖层
static const uint16_t BANNER_WARN_FG = C565(0x1a, 0x00, 0x02);
static const uint16_t BANNER_OK_FG   = C565(0x04, 0x22, 0x0f);

// 品牌色 → 工具 ID 映射
inline uint16_t brandColor(const char *id) {
  std::string s(id ? id : "");
  if (s == "claude") return CLA;
  if (s == "codex")  return COD;
  if (s == "gemini") return GEM;
  if (s == "grok")   return GRK;
  return GRK;
}
