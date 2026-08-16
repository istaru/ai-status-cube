#include "font_fallback.h"

#include "../fonts/custom_fonts.h"

const lv_font_t *smallLatinFont() {
  static lv_font_t font;
  static bool initialized = false;
  if (!initialized) {
    font = lv_font_montserrat_10;
    font.fallback = &lv_font_noto_sc_12;
    initialized = true;
  }
  return &font;
}
