idf_component_register(
    SRCS
        "main.cpp"
        "display.cpp"
        "ui/lvgl_setup.cpp"
        "ui/state_frame_render_adapter.cpp"
        "ui/components/boot.cpp"
        "ui/components/cnfont.cpp"
        "ui/components/face.cpp"
        "ui/components/font_fallback.cpp"
        "ui/components/footer.cpp"
        "ui/components/led_bar.cpp"
        "ui/components/overlays.cpp"
        "ui/components/status_header.cpp"
        "ui/components/weather_header.cpp"
        "ui/pages/page_arbiter.cpp"
        "ui/pages/page_chat.cpp"
        "ui/pages/page_overview.cpp"
        "ui/pages/page_ota.cpp"
        "ui/pages/page_saver.cpp"
        "ui/fonts/lv_font_noto_sc_12.c"
        "ui/fonts/lv_font_noto_sc_14.c"
        "ui/fonts/lv_font_press_start_8.c"
        "ui/fonts/lv_font_press_start_12.c"
        "ui/fonts/lv_font_press_start_16.c"
        "ui/fonts/lv_font_press_start_20.c"
        "ui/fonts/lv_font_press_start_40.c"
    INCLUDE_DIRS "." "ui" "ui/components" "ui/pages" "ui/fonts"
    REQUIRES driver esp_lcd esp_timer nvs_flash lvgl heap log
)

# 生成的字体 .c 用 #ifdef LV_LVGL_H_INCLUDE_SIMPLE 决定 include "lvgl.h" 还是
# "lvgl/lvgl.h"；main 组件只暴露 lvgl 组件根 include，必须走简单路径
target_compile_definitions(${COMPONENT_LIB} PRIVATE LV_LVGL_H_INCLUDE_SIMPLE=1)
