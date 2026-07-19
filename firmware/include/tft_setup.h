// TFT_eSPI 屏幕配置 + 全部 GPIO 引脚的唯一定义处。
//
// 2026-07-15 已按实物丝印照片核对（通用 ESP32-S3-N16R8 开发板，丝印批号
// "ESP32-S3 2025-V1.4"，44 针两排 + 双 USB-C）：以下引脚全部存在于该板的
// 引脚排（下排 3V3/3V3/RST/4/5/6/7/15/16/17/18/8/3/46/9/10/11/12/13/14/
// 5V/GND），且已避开 S3 的 strapping 脚 0/3/45/46、USB 脚 19/20、八线
// PSRAM 占用的 35-37，**无需再改，以下即为最终值**。
// 刷机用板上标 "USB"/"COM" 的那个 Type-C 口（经 CH340/CP210x 转串口），
// 不要用标 "USB-OTG" 的那个（直连 GPIO19/20，原生 USB，不能刷机）。
//
// 屏幕：2.0 寸 ST7789，320×240（见 ADR-0004），SPI 接法：
//   VCC→3V3  GND→GND  SCL(SCK)→TFT_SCLK  SDA(MOSI)→TFT_MOSI
//   RES→TFT_RST  DC→TFT_DC  CS→TFT_CS  BLK→TFT_BL（PWM 调光，A7）

#define ST7789_DRIVER
#define TFT_WIDTH  240
#define TFT_HEIGHT 320
// 实物面板走线是 BGR（不是 TFT_eSPI 对 ST7789 的默认 RGB），不加这行会红蓝通道
// 对调——品牌橙变蓝、青绿变黄绿（2026-07-18 实拍复现，见 firmware/README.md）。
#define TFT_RGB_ORDER TFT_BGR

#define TFT_MOSI 11   // 屏 SDA
#define TFT_SCLK 12   // 屏 SCL
#define TFT_CS   10
#define TFT_DC    8
#define TFT_RST   9
#define TFT_BL   14   // 背光，接 LEDC PWM（daemon 推的 brightness 映射到这里）
#define TFT_BACKLIGHT_ON HIGH

// —— 以下引脚本固件暂不使用，先占坑（引脚号已按实物确认，语音阶段接线时启用）——
#define PIN_I2S_MIC_SCK  4   // MS4030 麦克风（INMP441 兼容）
#define PIN_I2S_MIC_WS   5
#define PIN_I2S_MIC_SD   6
#define PIN_I2S_AMP_BCLK 15  // MAX98357A 功放
#define PIN_I2S_AMP_LRC  16
#define PIN_I2S_AMP_DIN  17
#define PIN_BUTTON       18  // 轻触按钮（另一脚接 GND）

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define SMOOTH_FONT

// 面包板 + 杜邦线阶段先用 20MHz（40MHz 在松散跳线上易信号完整性失败→黑屏）；
// 正式打样 PCB 后可回到 40MHz。
#define SPI_FREQUENCY 20000000
