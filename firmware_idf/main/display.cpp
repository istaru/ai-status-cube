#include "display.h"

#include "esp_log.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "hal/spi_types.h"

static const char *TAG = "display";

#define LCD_SPI_HOST      SPI3_HOST  // TFT_eSPI 默认 HSPI → S3 上是 SPI3_HOST
#define LCD_SPI_FREQ_HZ   (20 * 1000 * 1000)  // 面包板 + 杜邦线阶段 20MHz
#define LCD_PWM_FREQ_HZ   5000
#define LCD_PWM_BITS      LEDC_TIMER_8_BIT
#define LCD_PWM_CHANNEL   LEDC_CHANNEL_0
#define LCD_PWM_TIMER     LEDC_TIMER_0

static esp_lcd_panel_handle_t s_panel;

void displayInit(void) {
  spi_bus_config_t bus_cfg = {
      .mosi_io_num = LCD_PIN_MOSI,
      .miso_io_num = -1,
      .sclk_io_num = LCD_PIN_SCLK,
      .quadwp_io_num = -1,
      .quadhd_io_num = -1,
      .max_transfer_sz = LCD_H_RES * LCD_V_RES * 2,
  };
  ESP_ERROR_CHECK(spi_bus_initialize(LCD_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO));

  esp_lcd_panel_io_handle_t io_handle = NULL;
  esp_lcd_panel_io_spi_config_t io_cfg = {
      .cs_gpio_num = LCD_PIN_CS,
      .dc_gpio_num = LCD_PIN_DC,
      .spi_mode = 0,
      .pclk_hz = LCD_SPI_FREQ_HZ,
      .trans_queue_depth = 10,
      .lcd_cmd_bits = 8,
      .lcd_param_bits = 8,
  };
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(LCD_SPI_HOST, &io_cfg, &io_handle));

  esp_lcd_panel_dev_config_t panel_cfg = {
      .reset_gpio_num = LCD_PIN_RST,
      .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,  // 实物面板走线 BGR，见 tft_setup.h
      .bits_per_pixel = 16,
  };
  ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io_handle, &panel_cfg, &s_panel));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
  // 对齐 TFT_eSPI ST7789 初始化序列：无条件 INVON（见 ST7789_Init.h）
  ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, true));
  // rotation 1（横屏 320×240）：TFT_eSPI MADCTL = MX|MV|BGR
  ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(s_panel, true));
  ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, true, false));
  ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));
  ESP_LOGI(TAG, "ST7789 就绪：SPI3 20MHz，BGR，320x240 横屏，INVON 已开");
}

void displayDrawBitmap(int x0, int y0, int x1, int y1, const void *color_data) {
  esp_lcd_panel_draw_bitmap(s_panel, x0, y0, x1, y1, color_data);
}

void displayBacklightWrite(uint32_t duty) {
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LCD_PWM_CHANNEL, duty);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LCD_PWM_CHANNEL);
}

void displayBacklightInit(void) {
  ledc_timer_config_t timer_cfg = {
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .duty_resolution = LCD_PWM_BITS,
      .timer_num = LCD_PWM_TIMER,
      .freq_hz = LCD_PWM_FREQ_HZ,
      .clk_cfg = LEDC_AUTO_CLK,
  };
  ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

  ledc_channel_config_t channel_cfg = {
      .gpio_num = LCD_PIN_BL,
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .channel = LCD_PWM_CHANNEL,
      .intr_type = LEDC_INTR_DISABLE,
      .timer_sel = LCD_PWM_TIMER,
      .duty = 0,
      .hpoint = 0,
  };
  ESP_ERROR_CHECK(ledc_channel_config(&channel_cfg));
  displayBacklightWrite(255);  // TFT_BACKLIGHT_ON HIGH：上电即点亮
}
