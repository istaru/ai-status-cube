# firmware_idf：原生 ESP-IDF 迁移工程

这是 YOY 从 Arduino/pioarduino 主固件迁移到原生 ESP-IDF 5.5.4 的工程目录。

- `main/`：把原 Arduino 固件的显示、网络、语音、OTA、页面与组件代码迁入 IDF 工程。
- `components/`：通过组件管理或本地 source 引入 LVGL、TFT_eSPI、micro_tflite 等依赖。
- `partitions.csv`：生产形态双 OTA 分区，加上 `voice_data` 与 coredump。
- `sdkconfig.defaults`：保存 IDF 构建配置与迁移期兼容选项。

它不是 `firmware/` 的替换品，也不是 PlatformIO 工程；验证和烧录沿用 CONTEXT.md 的 macOS 约定。
