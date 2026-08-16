# 01 — 建立隔离 IDF POC 基线

**What to build:** 固件开发者可以在不影响 YOY 当前 Arduino/pioarduino 主固件的前提下，独立构建 ESP-IDF 5.5.4 的 ESP-TTS POC；该 POC 有可重复解析的组件版本、最小 Flash 分区和目标硬件配置，可作为后续端侧播报验证的稳定起点。

**Blocked by:** None — can start immediately.

**Status:** resolved

**Type:** prototype

- [x] 独立 POC 可在原生 ESP-IDF 5.5.4 环境重复构建，且组件、语音集与构建版本被显式锁定并记录。
- [x] POC 使用单 factory App 和独立 `voice_data` 分区；不包含 OTA、文件系统、ESP-SR `model`、ESP-Skainet 或 ESP-ADF。
- [x] POC 显式配置 ESP32-S3-N16R8、I2S1/MAX98357A 和 GPIO18 所需硬件值，不依赖 Arduino 主固件的构建注入或生成配置。
- [x] POC 启动日志记录 Flash、内部 RAM、PSRAM 和最大连续内存块，并能定位初始化失败原因。
- [x] 现有 `aicube` 构建仍可独立通过，证明 POC 没有污染主构建。
- [x] 不自动刷写真机，不修改现有生产分区、发布产物、状态帧或采集器边界。

## Answer

- 新增根目录隔离工程 `poc/esp-tts-idf-poc/`，构建版本固定为 `0.1.0-poc01`；原生 ESP-IDF `v5.5.4` 下的 `idf.py build` 与重复 `idf.py reconfigure` 已通过。`dependencies.lock` 锁定直接依赖 `espressif/esp-sr` `2.5.0`，重复配置前后的锁文件 SHA-256 均为 `59fdc3f47f0e02bd7312a839823d515d84bb17db135387a98e50ef1425a83596`。
- 分区表只有 NVS、PHY、一个 4 MiB factory app 和 `voice_data`（`data,fat`、3892 KiB，按 4 KiB Flash 扇区对齐）；没有 OTA、`otadata`、`model`、SPIFFS、LittleFS、coredump 或生产分区。工程不挂载或使用文件系统。
- `xiaole` voice-data 已锁定：2,938,039 bytes，SHA-256 为 `e4aaadc1566b984e3ffc47f654ff52ed3fb8f5af420ffb187bd8a8741706d382`；映像仅在运行时查找并 mmap `voice_data`，不自动写分区。
- 基线显式配置 ESP32-S3-N16R8、16 MiB QIO Flash、8 MiB OPI PSRAM、I2S1（GPIO15/16/17）与 GPIO18 轮询输入。启动日志包含实际 Flash 容量、内部 RAM/PSRAM 空闲量和最大连续块，以及 I2S/GPIO/mmap 的具体错误码。最终镜像 233,897 bytes，4 MiB factory 分区剩余 94%。
- 主机播放状态机测试与 `firmware/.venv-pioarduino/bin/pio run -e aicube` 均通过；未执行上传、`idf.py flash`、设备监视或任何设备写入。真机 mmap、TTS 初始化、出声和停止验收仍留给后续工单。
