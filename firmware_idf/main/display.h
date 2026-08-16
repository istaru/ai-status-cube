#pragma once

// esp_lcd ST7789 面板驱动 + 背光 ledc。引脚与 firmware/include/tft_setup.h
// 完全一致：ST7789 原生 240×320、BGR、20MHz，旋转 1（swap_xy+mirror_x）得到
// 320×240 横屏；面板行为对齐 TFT_eSPI ST7789 初始化（无条件 INVON）。

#include <stdbool.h>
#include <stdint.h>

#define LCD_H_RES 320
#define LCD_V_RES 240

#define LCD_PIN_SCLK 12
#define LCD_PIN_MOSI 11
#define LCD_PIN_CS   10
#define LCD_PIN_DC    8
#define LCD_PIN_RST   9
#define LCD_PIN_BL    14

// 初始化 SPI 总线 + ST7789 面板（含背光）。调用一次即可。
void displayInit(void);

// LVGL flush 回调用：把一块 bitmap 画到面板，坐标为左闭右闭。
void displayDrawBitmap(int x0, int y0, int x1, int y1, const void *color_data);

// 背光 ledc 定时器+通道初始化（上电即点亮）。5000Hz、8bit，由
// lvgl_setup 的 backlightInit 调用。
void displayBacklightInit(void);

// 背光占空比写 0-255（8bit）。由 lvgl_setup 的 backlight* 使用。
void displayBacklightWrite(uint32_t duty);
