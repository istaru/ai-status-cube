# 方案 1：原固件 UI 源码原样搬入（阶段 1 = 显示链路，阶段 2 = 网络与数据）
idf_component_register(
    SRCS "main.cpp" "lvgl_setup.cpp" "ota.cpp"
         "state_frame_consumer.cpp" "state_frame_render_adapter.cpp"
         "temporary_browsing.cpp"
         "network/aicube_network.cpp" "network/wifi_provisioning.cpp"
         "network/connection_lifecycle.cpp" "network/latest_frame_buffer.cpp"
         "voice/voice_audio.cpp"
         "voice/chat_tts_trigger.cpp"
         "voice/tts/tts_playback_idf.c" "voice/tts/playback_session.c"
         "voice/voice_wake_model.cpp" "voice/voice_wake_gate.cpp"
         "voice/voice_feature_stride.cpp"
         "pages/page_arbiter.cpp" "pages/page_chat.cpp" "pages/page_ota.cpp"
         "pages/page_overview.cpp" "pages/page_saver.cpp"
         "components/boot.cpp" "components/cnfont.cpp" "components/face.cpp"
         "components/font_fallback.cpp" "components/footer.cpp"
         "components/led_bar.cpp" "components/overlays.cpp"
         "components/status_header.cpp" "components/weather_header.cpp"
         "fonts/lv_font_noto_sc_12.c" "fonts/lv_font_noto_sc_14.c"
         "fonts/lv_font_press_start_8.c" "fonts/lv_font_press_start_12.c"
         "fonts/lv_font_press_start_16.c" "fonts/lv_font_press_start_20.c"
         "fonts/lv_font_press_start_40.c"
    INCLUDE_DIRS "." "pages" "components" "fonts" "network" "voice" "voice/tts"
    REQUIRES tft_espi lvgl espressif__arduino-esp32 nvs_flash esp_timer log
             arduino-json micro_tflite app_update driver mbedtls spi_flash
             esp_partition espressif__esp-sr
)
# 原固件把 tft_setup.h 作为全局 -include：main.cpp 直接用 TFT_MOSI/TFT_SCLK/
# PIN_BUTTON 等宏。这里与 tft_espi 组件保持一致，预包含同一份配置头。
target_compile_options(${COMPONENT_LIB} PRIVATE "-include${COMPONENT_DIR}/../components/tft_espi/include/tft_setup.h")
