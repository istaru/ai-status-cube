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

# 配网页头文件由 web/portal_preview.html 编译期生成（格式与 firmware/ 侧逐字一致），
# 生成到 build 目录、源码树不留静态副本，杜绝改了预览页忘同步的静默漂移。
# 整段必须放在 idf_component_register 之后：之前的代码在 IDF 依赖展开的脚本模式下
# 也会被执行，add_custom_target 之类命令在那里不可用。
idf_build_get_property(python PYTHON)
set(PORTAL_GEN_SCRIPT "${COMPONENT_DIR}/../tools/gen_portal_page.py")
set(PORTAL_SRC_HTML "${COMPONENT_DIR}/../../web/portal_preview.html")
set(PORTAL_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")

# configure 期先生成一次：保证全新 checkout 首次编译时头文件已存在。
execute_process(
    COMMAND ${python} ${PORTAL_GEN_SCRIPT} ${PORTAL_SRC_HTML} ${PORTAL_GEN_DIR}/portal_page.h
    RESULT_VARIABLE portal_gen_result
)
if(NOT portal_gen_result EQUAL 0)
    message(FATAL_ERROR "生成 portal_page.h 失败（退出码 ${portal_gen_result}）")
endif()
target_include_directories(${COMPONENT_LIB} PRIVATE "${PORTAL_GEN_DIR}")

# 每次 build 前再刷一遍：预览页改了就重写头文件，没改则脚本不写盘、不触发重编。
add_custom_target(portal_page_gen
    COMMAND ${python} ${PORTAL_GEN_SCRIPT} ${PORTAL_SRC_HTML} ${PORTAL_GEN_DIR}/portal_page.h
    BYPRODUCTS "${PORTAL_GEN_DIR}/portal_page.h"
    COMMENT "生成配网页头文件 portal_page.h"
    VERBATIM
)
add_dependencies(${COMPONENT_LIB} portal_page_gen)
