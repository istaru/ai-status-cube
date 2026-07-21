// LVGL 配置文件（firmware/lvgl-migration 分支）。
//
// 基于 lvgl@8.4.0 官方 lv_conf_template.h 精简而来（完整原文见
// .pio/libdeps/aicube/lvgl/lv_conf_template.h，该目录是 pio 拉库生成的，
// 不进版本库）。放在 include/ 下，配合 platformio.ini 里的
// -DLV_CONF_INCLUDE_SIMPLE，lvgl.h 会用 #include "lv_conf.h" 找到这里。
//
// 相对官方模板的关键改动：
// - LV_MEM_CUSTOM=1，直接用 malloc/free——arduino-esp32 在
//   board_build.arduino.memory_type=qio_opi 下 malloc 会自动走 PSRAM
//   （见 tft_setup.h/platformio.ini 的 PSRAM 配置），不用 LVGL 自己的静态内存池；
// - LV_TICK_CUSTOM=1，用 Arduino 的 millis() 供时基，不用在 loop() 里手动
//   调 lv_tick_inc()；
// - LV_FONT_MONTSERRAT_48=1，时钟页大字时间要用（对应现在 main.cpp 里
//   pageClock 的 Font8 大数字）；
// - LV_BUILD_EXAMPLES=0，省 Flash，摆件固件用不到 LVGL 自带的 examples。

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/*====================
   COLOR SETTINGS
 *====================*/

#define LV_COLOR_DEPTH 16

/*屏幕字节序在 main.cpp 的 flush_cb 里用 tft.setSwapBytes(true) 处理，
  这里不用 LVGL 自己再 swap 一次（避免重复交换/性能浪费）*/
#define LV_COLOR_16_SWAP 0

// 总览页"工作中"卡片同时用了渐变背景 + 边框透明度，LVGL 渲染这个组合需要建
// 离屏合成层；这个开关关着会导致建层失败（[DEBUG] 2026-07-18 实拍复现：
// 品牌色渲染不出来，两个不同品牌的格子都显示成同一种默认蓝，还带横向条纹）。
#define LV_COLOR_SCREEN_TRANSP 1
#define LV_COLOR_MIX_ROUND_OFS 0
#define LV_COLOR_CHROMA_KEY lv_color_hex(0x00ff00)

/*=========================
   MEMORY SETTINGS
 *=========================*/

#define LV_MEM_CUSTOM 1
#if LV_MEM_CUSTOM == 0
    #define LV_MEM_SIZE (48U * 1024U)
    #define LV_MEM_ADR 0
    #if LV_MEM_ADR == 0
        #undef LV_MEM_POOL_INCLUDE
        #undef LV_MEM_POOL_ALLOC
    #endif
#else
    #define LV_MEM_CUSTOM_INCLUDE <stdlib.h>
    #define LV_MEM_CUSTOM_ALLOC   malloc
    #define LV_MEM_CUSTOM_FREE    free
    #define LV_MEM_CUSTOM_REALLOC realloc
#endif

#define LV_MEM_BUF_MAX_NUM 16
#define LV_MEMCPY_MEMSET_STD 0

/*====================
   HAL SETTINGS
 *====================*/

#define LV_DISP_DEF_REFR_PERIOD 30
#define LV_INDEV_DEF_READ_PERIOD 30

#define LV_TICK_CUSTOM 1
#if LV_TICK_CUSTOM
    #define LV_TICK_CUSTOM_INCLUDE "Arduino.h"
    #define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())
#endif

#define LV_DPI_DEF 130

/*=======================
 * FEATURE CONFIGURATION
 *=======================*/

#define LV_DRAW_COMPLEX 1
#if LV_DRAW_COMPLEX != 0
    #define LV_SHADOW_CACHE_SIZE 0
    #define LV_CIRCLE_CACHE_SIZE 4
#endif

// 离屏合成层缓冲（开机动画整屏透明度渐入渐出用到）。层内容都是纯色+文字，
// 24KB 分块渲染没有可见影响；曾为排查渐变方格纹理临时调到 160KB，渐变取消后
// 恢复默认。
#define LV_LAYER_SIMPLE_BUF_SIZE          (24 * 1024)
#define LV_LAYER_SIMPLE_FALLBACK_BUF_SIZE (3 * 1024)

#define LV_IMG_CACHE_DEF_SIZE 0
#define LV_GRADIENT_MAX_STOPS 2
#define LV_GRAD_CACHE_DEF_SIZE 0

// 渐变纹理三轮实测（2026-07-18，像素转储确认渲染缓冲区本身是干净的平滑渐变，
// 剩下的都是 RGB565 色深不足在物理屏上的表现）：不抖动=横向色带；有序抖动=
// 棋盘格；误差扩散=颗粒。三种都肉眼可见，最终决定 UI 干脆不用大面积渐变
//（总览页卡片已改纯色），抖动随之关闭。若未来重新引入渐变，误差扩散
//（ERROR_DIFFUSION 1）是三者里最不显眼的。
#define LV_DITHER_GRADIENT 0
#if LV_DITHER_GRADIENT
    #define LV_DITHER_ERROR_DIFFUSION 1
#endif

#define LV_DISP_ROT_MAX_BUF (10*1024)

/*-------------
 * GPU（S3 没有专用 2D GPU，全部关闭）
 *-----------*/
#define LV_USE_GPU_ARM2D 0
#define LV_USE_GPU_STM32_DMA2D 0
#define LV_USE_GPU_RA6M3_G2D 0
#define LV_USE_GPU_SWM341_DMA2D 0
#define LV_USE_GPU_NXP_PXP 0
#define LV_USE_GPU_NXP_VG_LITE 0
#define LV_USE_GPU_SDL 0

/*-------------
 * Logging
 *-----------*/
#define LV_USE_LOG 1
#if LV_USE_LOG
    #define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
    #define LV_LOG_PRINTF 1
    #define LV_LOG_TRACE_MEM        0
    #define LV_LOG_TRACE_TIMER      0
    #define LV_LOG_TRACE_INDEV      0
    #define LV_LOG_TRACE_DISP_REFR  0
    #define LV_LOG_TRACE_EVENT      0
    #define LV_LOG_TRACE_OBJ_CREATE 0
    #define LV_LOG_TRACE_LAYOUT     0
    #define LV_LOG_TRACE_ANIM       0
#endif

/*-------------
 * Asserts
 *-----------*/
#define LV_USE_ASSERT_NULL          1
#define LV_USE_ASSERT_MALLOC        1
#define LV_USE_ASSERT_STYLE         0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ           0

#define LV_ASSERT_HANDLER_INCLUDE <stdint.h>
#define LV_ASSERT_HANDLER while(1);

/*-------------
 * Others
 *-----------*/
#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0
#define LV_USE_REFR_DEBUG 0

#define LV_SPRINTF_CUSTOM 0
#if LV_SPRINTF_CUSTOM
    #define LV_SPRINTF_INCLUDE <stdio.h>
    #define lv_snprintf  snprintf
    #define lv_vsnprintf vsnprintf
#else
    #define LV_SPRINTF_USE_FLOAT 0
#endif

#define LV_USE_USER_DATA 1

#define LV_ENABLE_GC 0

/*=====================
 *  COMPILER SETTINGS
 *====================*/

#define LV_BIG_ENDIAN_SYSTEM 0
#define LV_ATTRIBUTE_TICK_INC
#define LV_ATTRIBUTE_TIMER_HANDLER
#define LV_ATTRIBUTE_FLUSH_READY
#define LV_ATTRIBUTE_MEM_ALIGN_SIZE 1
#define LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_LARGE_RAM_ARRAY
#define LV_ATTRIBUTE_FAST_MEM
#define LV_ATTRIBUTE_DMA
#define LV_EXPORT_CONST_INT(int_value) struct _silence_gcc_warning
#define LV_USE_LARGE_COORD 0

/*==================
 *   FONT USAGE
 *===================*/

#define LV_FONT_MONTSERRAT_8  0
#define LV_FONT_MONTSERRAT_10 1  // 总览页 c2/c3 小档位（模型名/百分比/角标）用
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 0
#define LV_FONT_MONTSERRAT_18 0
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_22 0
#define LV_FONT_MONTSERRAT_24 0
#define LV_FONT_MONTSERRAT_26 0
#define LV_FONT_MONTSERRAT_28 0
#define LV_FONT_MONTSERRAT_30 0
#define LV_FONT_MONTSERRAT_32 0
#define LV_FONT_MONTSERRAT_34 0
#define LV_FONT_MONTSERRAT_36 0
#define LV_FONT_MONTSERRAT_38 0
#define LV_FONT_MONTSERRAT_40 0
#define LV_FONT_MONTSERRAT_42 0
#define LV_FONT_MONTSERRAT_44 0
/*时钟页大字时间用，对应现有裸绘版本里的 Font8*/
#define LV_FONT_MONTSERRAT_48 1

#define LV_FONT_MONTSERRAT_12_SUBPX      0
#define LV_FONT_MONTSERRAT_28_COMPRESSED 0
#define LV_FONT_DEJAVU_16_PERSIAN_HEBREW 0
#define LV_FONT_SIMSUN_16_CJK            0

#define LV_FONT_UNSCII_8  0  // 状态栏改用页脚同款 montserrat_10 后已无引用
#define LV_FONT_UNSCII_16 0

/*中文字库（票05）：Noto Sans SC（OFL 可商用）经 lv_font_conv 生成，
  覆盖 GB2312 全字库 + ASCII + 标点，两档字号 12/14px（bpp=2）。源文件
  在 src/fonts/lv_font_noto_sc_12.c / _14.c，供时钟/对话/横幅/开机等
  中文页面（票06-10）真实显示中文，不再降级英文。
  像素字库（A8 表情）：Press Start 2P（OFL 可商用）同样经 lv_font_conv 生成，
  只含 YOY 字母脸用到的 9 个字形（0OYoxy~·•），五档字号 8/12/16/20/40px，
  与预览页 docs/sim_cube_preview.html 的 --font-pixel 同源同款。
  其中 40 档专供开机页/等待页/配网页的大字标：像素字每字符宽 = 字号，
  40 档下 "YOY" 正好 120px 宽 × 40px 高。之所以单独出一档而不是对 20 档做
  2 倍 transform_zoom，是因为 LVGL 变换文字时会抗锯齿，像素字边缘会发虚。*/
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(lv_font_noto_sc_12) \
                               LV_FONT_DECLARE(lv_font_noto_sc_14) \
                               LV_FONT_DECLARE(lv_font_press_start_8) \
                               LV_FONT_DECLARE(lv_font_press_start_12) \
                               LV_FONT_DECLARE(lv_font_press_start_16) \
                               LV_FONT_DECLARE(lv_font_press_start_20) \
                               LV_FONT_DECLARE(lv_font_press_start_40)

#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_FONT_FMT_TXT_LARGE 0
#define LV_USE_FONT_COMPRESSED 0

#define LV_USE_FONT_SUBPX 0
#if LV_USE_FONT_SUBPX
    #define LV_FONT_SUBPX_BGR 0
#endif

#define LV_USE_FONT_PLACEHOLDER 1

/*=================
 *  TEXT SETTINGS
 *=================*/

#define LV_TXT_ENC LV_TXT_ENC_UTF8
#define LV_TXT_BREAK_CHARS " ,.;:-_"
#define LV_TXT_LINE_BREAK_LONG_LEN 0
#define LV_TXT_LINE_BREAK_LONG_PRE_MIN_LEN 3
#define LV_TXT_LINE_BREAK_LONG_POST_MIN_LEN 3
#define LV_TXT_COLOR_CMD "#"

#define LV_USE_BIDI 0
#if LV_USE_BIDI
    #define LV_BIDI_BASE_DIR_DEF LV_BASE_DIR_AUTO
#endif

#define LV_USE_ARABIC_PERSIAN_CHARS 0

/*==================
 *  WIDGET USAGE
 *================*/

#define LV_USE_ARC        1
#define LV_USE_BAR        1
#define LV_USE_BTN        1
#define LV_USE_BTNMATRIX  1
#define LV_USE_CANVAS     1
#define LV_USE_CHECKBOX   1
#define LV_USE_DROPDOWN   1
#define LV_USE_IMG        1

#define LV_USE_LABEL      1
#if LV_USE_LABEL
    #define LV_LABEL_TEXT_SELECTION 1
    #define LV_LABEL_LONG_TXT_HINT 1
#endif

#define LV_USE_LINE       1

#define LV_USE_ROLLER     1
#if LV_USE_ROLLER
    #define LV_ROLLER_INF_PAGES 7
#endif

#define LV_USE_SLIDER     1
#define LV_USE_SWITCH     1

#define LV_USE_TEXTAREA   1
#if LV_USE_TEXTAREA != 0
    #define LV_TEXTAREA_DEF_PWD_SHOW_TIME 1500
#endif

#define LV_USE_TABLE      1

/*==================
 * EXTRA COMPONENTS
 *==================*/

/*A8 表情动画（工作/冒汗/报错/空闲四档帧动画）用 animimg 播放位图精灵*/
#define LV_USE_ANIMIMG    1

#define LV_USE_CALENDAR   0
#define LV_USE_CHART      0
#define LV_USE_COLORWHEEL 0
#define LV_USE_IMGBTN     0
#define LV_USE_KEYBOARD   0
/*总览页的分段 LED 条用 LED 组件近似 .led-bar*/
#define LV_USE_LED        1
#define LV_USE_LIST       0
#define LV_USE_MENU       0
#define LV_USE_METER      0
#define LV_USE_MSGBOX     0

#define LV_USE_SPAN       1
#if LV_USE_SPAN
    #define LV_SPAN_SNIPPET_STACK_SIZE 64
#endif

#define LV_USE_SPINBOX    0
#define LV_USE_SPINNER    0
#define LV_USE_TABVIEW    0
#define LV_USE_TILEVIEW   0
#define LV_USE_WIN        0

/*-----------
 * Themes
 *----------*/

#define LV_USE_THEME_DEFAULT 1
#if LV_USE_THEME_DEFAULT
    /*屏幕本身固定深色主题（见 sim_cube_preview.html 注释：真实 LED 点阵屏
      不随浏览器主题变化），这里跟着定死成深色*/
    #define LV_THEME_DEFAULT_DARK 1
    #define LV_THEME_DEFAULT_GROW 1
    #define LV_THEME_DEFAULT_TRANSITION_TIME 80
#endif

#define LV_USE_THEME_BASIC 0
#define LV_USE_THEME_MONO 0

/*-----------
 * Layouts
 *----------*/

#define LV_USE_FLEX 1
#define LV_USE_GRID 1

/*---------------------
 * 3rd party libraries（都不需要，摆件不读文件系统/图片格式）
 *--------------------*/

#define LV_USE_FS_STDIO 0
#define LV_USE_FS_POSIX 0
#define LV_USE_FS_WIN32 0
#define LV_USE_FS_FATFS 0
#define LV_USE_FS_LITTLEFS 0
#define LV_USE_PNG 0
#define LV_USE_BMP 0
#define LV_USE_SJPG 0
#define LV_USE_GIF 0
#define LV_USE_QRCODE 0
#define LV_USE_FREETYPE 0
#define LV_USE_TINY_TTF 0
#define LV_USE_RLOTTIE 0
#define LV_USE_FFMPEG 0

/*-----------
 * Others
 *----------*/

#define LV_USE_SNAPSHOT 0
#define LV_USE_MONKEY 0
#define LV_USE_GRIDNAV 0
#define LV_USE_FRAGMENT 0
#define LV_USE_IMGFONT 0
#define LV_USE_MSG 0
#define LV_USE_IME_PINYIN 0

/*==================
* EXAMPLES / DEMOS（省 Flash，全部关闭）
*==================*/

#define LV_BUILD_EXAMPLES 0

#define LV_USE_DEMO_WIDGETS 0
#define LV_USE_DEMO_KEYPAD_AND_ENCODER 0
#define LV_USE_DEMO_BENCHMARK 0
#define LV_USE_DEMO_STRESS 0
#define LV_USE_DEMO_MUSIC 0

#endif /*LV_CONF_H*/
