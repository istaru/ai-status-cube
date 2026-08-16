# LVGL 8.4.0 本地组件（方案 1：从原固件 libdeps 搬入，配置走 lv_conf.h）
# 弃用官方 esp.cmake 的 Kconfig 路径——原固件用 lv_conf.h 手动配置，
# 这里对齐 platformio.ini 的三个编译标志：
#   LV_CONF_INCLUDE_SIMPLE=1   lvgl.h 用 #include "lv_conf.h" 找组件根目录的 lv_conf.h
#                              （官方 esp.cmake 同样走这个宏，见 env_support/cmake/esp.cmake）
#   LV_KCONFIG_IGNORE=1        跳过 lv_conf_kconfig.h 的 Kconfig 读取，只认 lv_conf.h
#   LV_LVGL_H_INCLUDE_SIMPLE=1 字体/源码统一 #include "lvgl.h"
file(GLOB_RECURSE SOURCES ${CMAKE_CURRENT_LIST_DIR}/src/*.c)

idf_component_register(
    SRCS ${SOURCES}
    INCLUDE_DIRS "." "src"
    PRIV_REQUIRES espressif__arduino-esp32)
# lv_conf.h 里 LV_TICK_CUSTOM_INCLUDE "Arduino.h"（时基走 millis()），
# 所以 LVGL 编译单元也要能看见 Arduino.h，PRIV_REQUIRES arduino 组件。
target_compile_definitions(${COMPONENT_LIB} PUBLIC
    LV_CONF_INCLUDE_SIMPLE=1
    LV_KCONFIG_IGNORE=1
    LV_LVGL_H_INCLUDE_SIMPLE=1)
