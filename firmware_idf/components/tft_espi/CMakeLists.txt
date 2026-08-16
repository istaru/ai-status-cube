idf_component_register(SRCS "TFT_eSPI.cpp"
                    INCLUDE_DIRS "." "include"
                    PRIV_REQUIRES espressif__arduino-esp32)

# 对齐原固件 platformio.ini build_flags：
#   USER_SETUP_LOADED：跳过 User_Setup.h，宏全部来自 -include 注入的 tft_setup.h
#   USE_HSPI_PORT：显式 HSPI（=SPI3_HOST），避免 Core 3.x 下 FSPI 基址计算野指针
#   BOARD_HAS_PSRAM：TFT_eSPI 依赖 PSRAM 支持
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    USER_SETUP_LOADED=1
    USE_HSPI_PORT=1
    BOARD_HAS_PSRAM=1
)
# 原固件用 `-include include/tft_setup.h` 强制预包含屏幕/引脚配置（无 include guard，
# 只注入一次；TFT_eSPI.cpp 经 USER_SETUP_LOADED 跳过 User_Setup.h）
target_compile_options(${COMPONENT_LIB} PRIVATE "-include${COMPONENT_DIR}/include/tft_setup.h")
# IDF 5.5 自带的 xtensa-esp-elf-gcc 14 对 TFT_eSPI 2.5.43 旧代码触发
# -Werror=misleading-indentation（TFT_eSPI_ESP32_S3.h:559），原固件工具链无此问题；
# 该库代码静态，仅豁免此警告，不影响其他组件。
target_compile_options(${COMPONENT_LIB} PRIVATE "-Wno-misleading-indentation")
