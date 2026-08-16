# 调研：ESP-TTS、ESP-SR（Skainet）与 ESP-ADF 兼容性

> 调研日期：2026-08-15  
> 项目基线：ESP32-S3-N16R8（16 MB Flash / 8 MB OPI PSRAM）、PlatformIO + pioarduino `55.03.39`、Arduino Core `3.3.9`、ESP-IDF `5.5.4`。  
> 证据范围：乐鑫官方文档、乐鑫官方 GitHub 源码与乐鑫组件注册页；仅在核对 pioarduino 接入边界时使用其 `55.03.39` 官方发布源码。本文没有改动主固件、没有编译，也没有刷写；“可编译/可运行”以外的表述均严格区分为源码/清单已确认或尚待验证。

## 结论

1. **ESP-SR 是当前基线唯一有官方 Arduino 接口的候选。** Arduino-ESP32 `3.3.9` 已包含 `ESP_SR` 库、示例和 `esp_sr_16.csv` 分区表；其 HAL 直接调用 `esp_srmodel_init("model")`、AFE、WakeNet 与 MultiNet。因此，在不脱离 `framework = arduino` 的前提下，应优先用该包装层验证 WakeNet/AFE，而不是把 ESP-SR 仓库作为普通 `lib_deps` 库加入。[Arduino Core `ESP_SR` 库](https://github.com/espressif/arduino-esp32/tree/3.3.9/libraries/ESP_SR)、[包装层初始化实现](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/src/esp32-hal-sr.c)、[官方示例](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/examples/Basic/Basic.ino)
2. **ESP-SR `2.5.0` 的清单只声明 ESP-IDF `>=5.0`，故 IDF `5.5.4` 满足其声明的下限；但乐鑫没有在该清单中声明 `5.5.4` 的逐 patch 构建认证。** ESP32-S3 是 WakeNet、AFE 与 MultiNet 的支持目标。这个结论是“版本约束满足”，不是对本项目 PlatformIO 构建成功的承诺。[ESP-SR `2.5.0` manifest](https://github.com/espressif/esp-sr/blob/master/idf_component.yml)、[组件注册页](https://components.espressif.com/components/espressif/esp-sr)
3. **ESP-TTS 可随 ESP-SR 组件使用于 S3，但官方 Arduino `ESP_SR` 包装库没有暴露 ESP-TTS API。** ESP-TTS 是 `esp-sr` 仓库内被根 CMake 链接的预编译库；Arduino 包装源只包含 SR 的模型加载、AFE/WakeNet/MultiNet 接口。项目若坚持 Arduino/PlatformIO，需要自行验证“将 IDF 组件注入 Arduino 构建”的路径；官方未提供针对 pioarduino 的一键接入说明。[ESP-SR 根 CMake](https://github.com/espressif/esp-sr/blob/master/CMakeLists.txt)、[ESP-TTS 文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html)、[Arduino `ESP_SR` 源目录](https://github.com/espressif/arduino-esp32/tree/3.3.9/libraries/ESP_SR/src)
4. **ESP-TTS 不能复用 ESP-SR 的 `model` 分区。** TTS 文档要求名为 `voice_data`、类型 `data`、子类型 `fat` 的独立分区，并将整个分区通过 `esp_partition_mmap()` 映射后传给 `esp_tts_voice_set_init()`；SR 则使用标签固定为 `model` 的模型分区。两种二进制格式、标签和加载入口不同。[ESP-TTS 编程指南](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html)、[ESP-SR 模型分区指南](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/flash_model/README.html)
5. **16 MB Flash 是组合接入的首要硬约束。** Arduino 的 `esp_sr_16.csv` 为 `model` 单独给出 `0x3E0000`（约 3.875 MiB）；ESP-TTS 官方测试分区为 `voice_data` 给出 3890 KiB。两者合计约 7.67 MiB，尚未包含两个 OTA app、NVS、文件系统和 coredump，不能直接叠加到当前默认 16 MB 双 OTA 分区表，必须按实际固件尺寸重新布局。[Arduino `esp_sr_16.csv`](https://github.com/espressif/arduino-esp32/blob/3.3.9/tools/partitions/esp_sr_16.csv)、[ESP-TTS 官方测试分区表](https://github.com/espressif/esp-sr/blob/master/test_apps/esp-tts/partitions.csv)
6. **ESP-ADF `release/v2.x` / `v2.8` 官方支持 ESP-IDF release/v5.5，因而与 IDF `5.5.4` 的 IDF 维度兼容。** 但 ADF 是 IDF/CMake 工程及一组组件，不是 Arduino 库；将其全量并入当前 Arduino PlatformIO 固件没有官方接入路径。其 `v2.8` 还固定了 ESP-SR 子模块 `2.1.5`，而独立 ESP-SR 当前 manifest 是 `2.5.0`，混用会有重复组件名、预编译库与 API/模型配置不一致的高风险，应二选一而非叠加。[ADF `v2.8` 支持矩阵](https://github.com/espressif/esp-adf/blob/v2.8/README.md)、[ADF `v2.8` 的 ESP-SR gitlink](https://github.com/espressif/esp-adf/tree/v2.8/components/esp-sr)、[随 ADF 固定的 ESP-SR `2.1.5` manifest](https://github.com/espressif/esp-sr/blob/8ecc462b44ee430bbdde6fd76ce2f956efdbd9be/idf_component.yml)、[当前 ESP-SR manifest](https://github.com/espressif/esp-sr/blob/master/idf_component.yml)

## 1. 版本与接入形态核验

| 项目 | 已确认的官方版本/兼容声明 | 对本项目的判断 | 接入边界 |
|---|---|---|---|
| ESP-SR | 组件注册页列出的当前版本为 `2.5.0`；manifest 要求 IDF `>=5.0`，并声明 `esp-dsp 1.8.0`、`dl_fft >=0.6.0`、`esp-dl >=3.3.9` 与 `cjson ^1.7.19` 依赖。 | **版本下限通过**；S3 是支持目标。IDF 5.5.4 的实际链接仍须独立编译验证。 | 原生形态是 ESP-IDF managed component；Arduino `3.3.9` 另有内置 `ESP_SR` 包装层。 [manifest](https://github.com/espressif/esp-sr/blob/master/idf_component.yml)、[注册页](https://components.espressif.com/components/espressif/esp-sr)、[Arduino 示例](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/examples/Basic/Basic.ino) |
| ESP-TTS | 不存在独立 `esp-tts` 组件仓库；它位于 ESP-SR 仓库的 `esp-tts/`，根组件 CMake 在 S3 链接 `libesp_tts_chinese.a` 和 `libvoice_set_xiaole.a`。文档仅声明中文、UTF-8 输入、流式 16 kHz/16-bit/单声道 PCM 输出。 | **可作为 ESP-SR 组件的一部分研究**；不能仅凭 Arduino `ESP_SR` 库得出 TTS 可直接调用。 | 官方例程是 IDF component API；当前没有查到乐鑫针对 Arduino/PlatformIO 的 ESP-TTS 包装或教程。 [根 CMake](https://github.com/espressif/esp-sr/blob/master/CMakeLists.txt)、[ESP-TTS 源目录](https://github.com/espressif/esp-sr/tree/master/esp-tts)、[TTS 文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html) |
| ESP-Skainet | 仓库是智能语音助手的**示例/应用集合**；其当前 WakeNet 示例依赖 `espressif/esp-sr ^2.1.0`，AFE 示例依赖 `^2.1.3`，中文 TTS 示例依赖 `^2.0.0-rc.2`。 | **不是应与 ESP-SR 另行并装的运行时组件。** 应把它用作针对 ESP-IDF 的参考示例；不要把示例依赖与自主锁定的 ESP-SR 版本混拼。 | 在独立 IDF 示例中参考，或只移植所需 API；不建议把整个仓库作为 Arduino 库。 [Skainet 仓库](https://github.com/espressif/esp-skainet)、[WakeNet manifest](https://github.com/espressif/esp-skainet/blob/master/examples/wake_word_detection/wakenet/main/idf_component.yml)、[AFE manifest](https://github.com/espressif/esp-skainet/blob/master/examples/wake_word_detection/afe/main/idf_component.yml)、[TTS manifest](https://github.com/espressif/esp-skainet/blob/master/examples/chinese_tts/main/idf_component.yml) |
| ESP-ADF | `release/v2.x` 与 tag `v2.8` 的官方矩阵都标为支持 IDF release/v5.5；`v2.8` 所固定的 ESP-IDF gitlink 指向 `v5.5.3` 提交。 | **IDF 主版本兼容已确认。** 5.5.4 比其固定提交高一个 patch，且支持矩阵覆盖 v5.5，但本项目 Arduino + pioarduino 下的实际兼容性未确认。 | 仅建议未来需要 ADF pipeline/codec 时新建原生 IDF 试验工程；不要全量并入主 Arduino 工程。 [ADF 矩阵](https://github.com/espressif/esp-adf/blob/release/v2.x/README.md)、[ADF `v2.8` IDF gitlink](https://github.com/espressif/esp-adf/tree/v2.8/esp-idf) |

### 1.1 PlatformIO + Arduino 的具体判断

- 项目当前 `framework = arduino`，而官方 Arduino Core `3.3.9` 的 `ESP_SR` 库版本同为 `3.3.9`，`architectures=esp32`，并提供 16 kHz/16-bit 音频示例。这是目前最短的**官方 Arduino API** 路径。[`library.properties`](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/library.properties)、[Basic 示例](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/examples/Basic/Basic.ino)
- 该 Arduino HAL 在 S3/P4 和已配置模型来源时才会编译 SR 逻辑，并在未选 `esp_sr_8`、`esp_sr_16` 或 `esp_sr_32` 分区时明确给出编译期 warning。因此，SR 的最小验证必须同时验证库**和**适配的 `model` 分区，不能只 `#include <ESP_SR.h>`。[条件编译与分区检查](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/src/esp32-hal-sr.c)、[Arduino 分区文件](https://github.com/espressif/arduino-esp32/tree/3.3.9/tools/partitions)
- ESP-SR 官方的 Arduino 模型流程仍要求根据 `sdkconfig`、ESP-SR 路径和构建目录运行 `movemodel.py` 产出 `srmodels.bin` 并写入模型分区；这不是普通 Arduino `lib_deps` 可自动完成的动作。PlatformIO/pioarduino 是否能无补丁复用该生成/写入流程，**未能从乐鑫资料确认**。[官方模型加载文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/flash_model/README.html)
- ESP-TTS 文档展示的是 `esp_tts.h`、`esp_partition.h` 和 IDF I2S 调用；Arduino `ESP_SR` 的公开 wrapper 只定义 SR 事件/命令和 SR 模式。故“ESP-TTS 在当前 Arduino + pioarduino 中可直接调用”是**未确认事项**，不能据此修改 `lib_deps` 或主固件。[TTS 编程示例](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html)、[Arduino ESP_SR 头文件](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/src/ESP_SR.h)
- 对需要同时使用 ESP-SR/TTS/ADF 的路线，乐鑫官方受支持的共存形态是**ESP-IDF 主导、Arduino 作为 component**：在 IDF CMake 中加入 `espressif/arduino-esp32^3.3.9`，使用 `app_main()`/`initArduino()` 并满足其 Kconfig 前提。它比在 Arduino-only 工程内把多个 IDF 组件当作 `lib_deps` 更接近官方构建语义。[Arduino 作为 ESP-IDF component 的官方指南](https://docs.espressif.com/projects/arduino-esp32/en/latest/esp-idf_component.html)
- pioarduino `55.03.39` 自己实现了 Arduino-only ComponentManager 兼容层，并明确限制此模式不能同时包含 `espidf` framework；因此若选择当前 PlatformIO Arduino 主线，只能把它当作**隔离试验路径**，逐项验证依赖解析、sdkconfig、模型生成和链接，而不能把它等同于原生 IDF CMake 兼容性。[pioarduino Arduino 构建器](https://raw.githubusercontent.com/pioarduino/platform-espressif32/55.03.39/builder/frameworks/arduino.py)、[pioarduino ComponentManager 实现](https://raw.githubusercontent.com/pioarduino/platform-espressif32/55.03.39/builder/frameworks/component_manager.py)

## 2. ESP-TTS：语音集、分区与 mmap 约束

### 2.1 必须单列 `voice_data`，不能使用 `model`

官方 TTS 示例的精确查找和初始化顺序是：

1. 用 `esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "voice_data")` 找分区；
2. 对分区的 `0..part->size` 调用 `esp_partition_mmap()`；
3. 将映射指针传入 `esp_tts_voice_set_init()`；
4. 合成时循环调用 `esp_tts_stream_play()`，将 16 kHz/16-bit/mono PCM 推给 I2S。

这说明 TTS voice set 是常驻 Flash 映射的运行时依赖，分区丢失、名称不匹配或映射失败都不能降级为正常 TTS。官方测试用例的 `voice_data` 是 `data, fat, 3890K`；实际源码内四份 voice data 文件分别为 2,913,777 至 3,821,311 bytes，因而设计分区时必须以**实际选用的 voice set 加余量**为准，而不是把 benchmark 的单一 “2.2 MB” 项当成通用分区大小。[TTS 文档代码](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html)、[官方 TTS 测试分区](https://github.com/espressif/esp-sr/blob/master/test_apps/esp-tts/partitions.csv)、[语音数据目录](https://github.com/espressif/esp-sr/tree/master/esp-tts/esp_tts_chinese)

### 2.2 IDF 5.5.4 的 mmap 生命周期与对齐

- `esp_partition_mmap()` 不要求调用者提供 64 KiB 对齐 offset：若 Flash 地址不对齐，IDF 会向下扩展实际映射范围；返回指针仍调整到请求 offset。请求范围则必须位于分区内。[IDF 5.5.4 `esp_partition.h`](https://github.com/espressif/esp-idf/blob/v5.5.4/components/esp_partition/include/esp_partition.h)
- 成功映射的 handle 必须保留；不用时传给 `esp_partition_munmap()`。重叠映射存在时，释放一个 handle 不保证马上解除整个映射。TTS 若让 voice 在整个运行期可用，应将 handle 与 voice 的生命周期绑定，析构/停用时再 unmap，不能初始化函数返回后立即 unmap。[IDF 5.5.4 分区 API](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/storage/partition.html)
- 旧 TTS 文档代码使用 `spi_flash_mmap_handle_t` / `SPI_FLASH_MMAP_DATA` 名称；IDF 5.5.4 的公开分区 API 采用 `esp_partition_mmap_handle_t` / `ESP_PARTITION_MMAP_DATA`。两者是否在当前 Arduino 打包头文件中保留兼容别名，**尚未确认**；移植时应以实际 IDF 5.5.4 头文件与编译结果为准，优先采用现行 API 名称。[旧 TTS 文档示例](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html)、[IDF 5.5.4 头文件](https://github.com/espressif/esp-idf/blob/v5.5.4/components/esp_partition/include/esp_partition.h)

### 2.3 资源账本

| 资源 | 官方事实 | 对 N16R8 的含义 |
|---|---|---|
| TTS 运行资源 | 官方 benchmark 给出 TTS Flash 2.2 MB、运行 RAM 20 KB；速度档 0–5 的合成速度为 4.5× 至 1.8× 实时。该表未给出 TTS 独立 PSRAM 数字。 | 不能把未给出的 PSRAM 当作 0；需要与 LVGL、网络、录音缓冲共同实测。 [官方 benchmark](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/benchmark/README.html) |
| TTS voice 分区 | 官方测试表给 3890 KiB；当前源码 voice 文件约 2.78–3.64 MiB。 | 预留约 3.9 MiB 是有官方测试分区依据的保守起点，但不等同所有版本/音色的固定要求。 [测试分区](https://github.com/espressif/esp-sr/blob/master/test_apps/esp-tts/partitions.csv)、[voice 文件](https://github.com/espressif/esp-sr/tree/master/esp-tts/esp_tts_chinese) |
| SR `model` 分区 | Arduino S3 16 MB 模板分配 `0x3E0000`；ESP-SR 通用文档示例为 6000K，要求按实际模型调整。 | 不能同时把 3.875 MiB 当作所有 SR 组合的保证值；先由选择模型生成 `srmodels.bin`，再定表。 [Arduino 模板](https://github.com/espressif/arduino-esp32/blob/3.3.9/tools/partitions/esp_sr_16.csv)、[模型文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/flash_model/README.html) |
| AFE/SR | S3 benchmark 中 WakeNet9 双通道约 324 KB PSRAM、16 KB 内部 RAM；含 AEC/NS/VAD/WakeNet 的单麦克风+回放参考配置约 740–776 KB PSRAM、49–60 KB 内部 RAM。 | 8 MB PSRAM 有容量基础，但 AFE 与图形/音频缓冲并发时仍需量测最大连续块。 [官方 benchmark](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/benchmark/README.html) |

### 2.4 16 MB Flash 的分区设计原则

当前主固件使用默认 16 MB 双 OTA 分区；官方 Arduino SR 模板本身即改为两个 3 MiB app、6 MiB SPIFFS、约 3.875 MiB `model`。TTS 官方测试则是单 4 MiB factory app 加约 3.80 MiB `voice_data`。这些是**各自示例**，不是可直接拼接的通用表；尤其 ADF HTTP-MP3 示例的 factory app=3 MiB 只是该示例的分区，不能据此宣称 ADF 或主固件最低只需 3 MiB。[SR 16 MB 模板](https://github.com/espressif/arduino-esp32/blob/3.3.9/tools/partitions/esp_sr_16.csv)、[TTS 测试表](https://github.com/espressif/esp-sr/blob/master/test_apps/esp-tts/partitions.csv)、[ADF HTTP-MP3 示例表](https://github.com/espressif/esp-adf/blob/v2.8/examples/player/pipeline_http_mp3/partitions.csv)

因此，若同时需要 OTA + WakeNet/AFE + ESP-TTS，应先冻结下面四个输入再生成**项目专用** CSV：实际 app 二进制峰值、目标 `srmodels.bin`、目标 voice data、最小文件系统/OTA 策略。未量出这些数值前，不应改动现有分区表。

## 3. ESP-SR / Skainet：依赖、模型与音频边界

### 3.1 最小 WakeNet 与 AFE 的选择

- 官方 Arduino 示例要求 I2S 数据为 16 kHz、16 bit，并用 `SR_INPUT_FORMAT` 描述 `M`（麦克风）、`R`（播放参考）和 `N`（未用）通道；单麦克风直通应使用 `"M"`，需要播放时唤醒/AEC 才引入 `R` 与 AFE。[官方 Arduino 示例](https://github.com/espressif/arduino-esp32/blob/3.3.9/libraries/ESP_SR/examples/Basic/Basic.ino)、[AFE 文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/audio_front_end/README.html)
- 直接 WakeNet 的资源明显低于含 AEC/NS/VAD 的完整 AFE；故当前单麦克风场景的最小试验应是**官方预训练 WakeNet + `M` 单通道**，在证实“播放时仍需唤醒”后才升级 AFE。这个顺序由官方资源基准支持，不等于默认即可获得 AEC。[官方资源基准](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/benchmark/README.html)
- Skainet 的功能示例只是对 ESP-SR managed component 的版本范围声明，不应与 Arduino Core 已打包的 SR runtime、或单独 `espressif/esp-sr` 2.5.0 同时拉入。否则组件解析得到的具体版本会由版本约束/锁文件决定，而不是由应用意图决定。[Skainet WakeNet manifest](https://github.com/espressif/esp-skainet/blob/master/examples/wake_word_detection/wakenet/main/idf_component.yml)、[ESP-IDF Component Manager 依赖文档](https://docs.espressif.com/projects/idf-component-manager/en/latest/reference/manifest_file.html)

### 3.2 SR 模型的 mmap 窗口

ESP-SR 的 `srmodel_mmap_init()` 会按 64 KiB 页查询可用 Flash mmap 空间，在可用页不足以覆盖 `model` 分区时失败，随后映射模型分区。因此 Flash 分区容量足够并不必然表示模型能初始化：应用 XIP、SR 模型、TTS `voice_data` 以及其他映射也会竞争有限的运行时 mmap 窗口。最小 POC 应在模型初始化前后记录可用 mmap 页数和初始化返回值。[ESP-SR `srmodel_mmap_init()` 源码](https://github.com/espressif/esp-sr/blob/master/src/model_path.c)、[IDF 5.5.4 分区映射 API](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/storage/partition.html)

### 3.3 自定义唤醒词的产品风险

ESP-SR 文档提供预训练 WakeNet 模型及官方定制渠道；仓库公开的是推理组件、模型和接口，而不是完整 WakeNet 自助训练工具链。故当前“你好佑伊”若无官方模型，不能把 ESP-SR 当作 microWakeWord 的本地自训替代品；先用官方预训练中文模型完成技术验证，正式替换要以取得正式模型为前提。[WakeNet 文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/wake_word_engine/README.html)、[官方定制说明](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html)、[ESP-SR 仓库](https://github.com/espressif/esp-sr)

## 4. ESP-ADF：兼容性、冲突与外部 RAM/DMA

### 4.1 应作为原生 IDF 候选，而非 Arduino 库

ADF `release/v2.x` 已在官方支持表中标记 IDF v5.5 为 supported；其 `v2.8` 则固定使用 IDF `v5.5.3` 提交，故对 IDF `5.5.4` 的**版本系列支持**是已确认的。ADF 自身由 audio pipeline、audio stream、audio SAL、板级驱动等 IDF components 组成，并以 CMake component 文件组织；这与当前 Arduino-only PlatformIO 工程的构建模型不同。[ADF 支持表](https://github.com/espressif/esp-adf/blob/release/v2.x/README.md)、[audio pipeline CMake](https://github.com/espressif/esp-adf/blob/v2.8/components/audio_pipeline/CMakeLists.txt)、[I2S stream 源码](https://github.com/espressif/esp-adf/blob/v2.8/components/audio_stream/i2s_stream_idf5.c)

因此推荐结论为：

- **不将完整 ADF 合入当前主固件。** 这样可避免替换 Arduino I2S/任务模型、引入 ADF 组件树及其绑定 ESP-SR `2.1.5` 的影响。
- 若以后必须要 ADF 的 HTTP/文件解码、pipeline 或 codec 元素，先新建独立的**纯 ESP-IDF 5.5.4** 验证工程，版本锁为 ADF `v2.8` 或当时的 `release/v2.x`；通过后再决定保留 Arduino 还是整体迁移 IDF。
- 这是架构风险规避建议，并非官方宣称二者“绝对不能共存”；官方资料**未提供** Arduino+p ioarduino+ADF 的受支持组合或迁移指南。

### 4.2 PSRAM、DMA 与 cache 的已知限制

- ADF 的 `audio_malloc()` 在 `CONFIG_SPIRAM_BOOT_INIT` 打开时偏向 `MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT`；`audio_calloc_inner()` 则优先内部内存、再回退 PSRAM。故 ADF 使用 PSRAM 是真实源码行为，但不代表任意 I2S DMA buffer 都自动安全。[ADF audio_mem.c](https://github.com/espressif/esp-adf/blob/v2.8/components/audio_sal/audio_mem.c)
- IDF 5.5.4 的 S3 外部 RAM 文档明确要求 **DMA descriptor 必须位于内部内存**，并警告 DMA 访问 PSRAM 的带宽有限，CPU 同时访问 PSRAM 时更明显。对于具体 I2S 驱动版本/缓冲配置是否可把 payload 放 PSRAM，官方该页没有给出“一律可以”的结论，必须按目标 I2S 配置逐项实测；descriptor 不能放 PSRAM 是确定约束。[IDF 5.5.4 S3 外部 RAM 指南](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-guides/external-ram.html)
- Flash cache 被禁用时 PSRAM 同样不可访问，访问会导致非法 cache access；大于 32 KB 的块访问还可能降低速度并驱逐 Flash cache。语音录音/播放、LVGL 和 TTS 并发时，不能在 cache-disabled 临界区触摸 PSRAM audio buffer 或图形 buffer。[同一官方指南](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-guides/external-ram.html)
- 实测门槛应至少记录：`heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)`、DMA descriptor/buffer 的 capability、I2S underrun/overrun、AFE/TTS/LVGL 同时运行时的峰值 PSRAM 与内部 RAM。前两项来自 IDF capability 分配模型，最后两项是为验证上述约束而设的项目验收项。[IDF 内存分配能力文档](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/system/mem_alloc.html)

## 5. 建议的最小接入顺序与可回退点

下列顺序是**后续实施建议**，本次未执行其中任何代码/分区/刷写操作。

| 阶段 | 最小目标与限定 | 完成判据 | 明确回退点 |
|---|---|---|---|
| 0. 基线冻结 | 保持主固件、当前分区表、MicroTFLite 唤醒链路完全不变；记录 app 实际 `.bin` 大小及当前分区。 | 不出现主固件 diff。 | 无需回退。 |
| 1. SR 独立编译验证 | **首选原生 ESP-IDF 5.5.4 POC**，锁定 ESP-SR 版本、使用官方预训练模型和 `M` 单通道；若必须评估 pioarduino，则另建 Arduino-only 试验，不能同时声明 `espidf` framework。 | IDF 路径能生成/解析 `srmodels.bin`；Arduino 试验路径还须确认包装库、ComponentManager 与分区检查均正常。 | 删除独立 POC/试验构建产物，主固件未受影响。 [模型文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/flash_model/README.html)、[Arduino as component](https://docs.espressif.com/projects/arduino-esp32/en/latest/esp-idf_component.html)、[pioarduino 构建器](https://raw.githubusercontent.com/pioarduino/platform-espressif32/55.03.39/builder/frameworks/arduino.py) |
| 2. SR 真机最小验证 | 经用户另行许可后，才将 `srmodels.bin` 写入独立验证分区并检查 WakeNet。**本次不刷写。** | 16 kHz/16-bit I2S 数据能被检测，且不影响现有主固件回归基线。 | 恢复原分区表和原应用镜像；不触动 MicroTFLite 主链路。 |
| 3. TTS 仅构建 POC | 在独立原生 IDF POC 中，固定 ESP-SR 版本，加入 `voice_data` 并使用 IDF 5.5.4 的 `esp_partition_mmap`/`munmap` 生命周期；不与 SR 分区先行合并。 | TTS 可合成并从映射 voice set 输出 PCM；记录 voice 分区真实容量。 | 删除 POC；主 Arduino 工程没有分区变更。 [TTS API](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html)、[IDF mmap API](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/storage/partition.html) |
| 4. 分区容量决策 | 用阶段 1/3 的真实 `srmodels.bin`、voice data 与实际 app 尺寸，设计项目专用 16 MB CSV；明确 OTA 取舍。 | 静态算账后所有分区不重叠，预留升级和 coredump 策略已确认。 | 不替换 `board_build.partitions` 即仍使用当前表。 |
| 5. 选择一路整合 | **二选一**：保留 Arduino 并只接经验证的 SR；或为 ADF/ESP-TTS 需求迁移为原生 IDF。不要在单次改动中同时引入 ADF、ESP-SR 2.5、Skainet 和 TTS。 | 依赖锁文件仅存在一套 SR runtime；回归测试覆盖唤醒、录音、显示和播放。 | 在合并前保留当前 Arduino/MicroTFLite 版本；按独立提交或 feature flag 回退。 |
| 6. 最后才引入 AFE/ADF | 仅在播放时唤醒、AEC 或复杂解码有明确需求时评估；先测 DMA 与 PSRAM 并发。 | 内部 RAM、PSRAM、I2S underrun/overrun 和 cache-disabled 路径均通过压测。 | 保持单麦 WakeNet 或原有 wake 链路；不因 ADF 试验替换主音频路径。 |

## 6. 依赖/冲突清单

| 风险 | 证据与影响 | 处理原则 |
|---|---|---|
| `model` 与 `voice_data` 混用 | SR 使用 `model`，TTS 用 `data,fat,voice_data` 且 mmap；二者不能共用一个分区。 | 分开命名、分开容量预算、分开加载和更新。 [SR](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/flash_model/README.html)、[TTS](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html) |
| 16 MB 与双 OTA 冲突 | SR 模板与 TTS 测试表已经分别消耗约 3.875 MiB 和 3.80 MiB。 | 不照抄任一示例；先算实际 app、模型、voice 和文件系统。 [SR 表](https://github.com/espressif/arduino-esp32/blob/3.3.9/tools/partitions/esp_sr_16.csv)、[TTS 表](https://github.com/espressif/esp-sr/blob/master/test_apps/esp-tts/partitions.csv) |
| ESP-SR 版本漂移 | Skainet 示例使用 `^2.0.0-rc.2` 到 `^2.1.3`；ADF `v2.8` 固定 2.1.5；独立当前 ESP-SR 为 2.5.0。 | 只选择一套 SR runtime 并显式锁版本；不要依赖浮动 `^` 自动选中。 [Skainet](https://github.com/espressif/esp-skainet/tree/master/examples)、[ADF 2.1.5](https://github.com/espressif/esp-sr/blob/8ecc462b44ee430bbdde6fd76ce2f956efdbd9be/idf_component.yml)、[ESP-SR 2.5](https://github.com/espressif/esp-sr/blob/master/idf_component.yml) |
| ADF 与 Arduino 构建边界 | ADF 的官方入口为 IDF component/CMake；Arduino 有独立 SR wrapper，但无 ADF/ESP-TTS wrapper。 | ADF 放独立 IDF 工程；未验证前不全量引入 pioarduino 主工程。 [ADF 组件](https://github.com/espressif/esp-adf/tree/v2.8/components)、[Arduino SR](https://github.com/espressif/arduino-esp32/tree/3.3.9/libraries/ESP_SR) |
| PSRAM/DMA/cache | descriptor 必须内部 RAM；PSRAM DMA 带宽有限；cache disable 时 PSRAM 不可访问。 | DMA descriptor 显式 internal；payload 是否 PSRAM 必做 I2S 实测；cache-disabled 临界区不访问 PSRAM。 [IDF 外部 RAM 指南](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-guides/external-ram.html) |
| 自定义“你好佑伊”模型 | ESP-SR 并未公开完整本地 WakeNet 训练流程；正式模型来源仍受官方模型/定制路径限制。 | 先拿官方预训练模型验证技术链路；主固件暂保留 microWakeWord 自训路线。 [WakeNet 文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/wake_word_engine/README.html)、[定制流程](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html) |

## 7. 未能确认的事项

以下项目刻意不以推测写成结论：

1. pioarduino `55.03.39` 的实际 framework 包是否完整携带 Arduino Core `3.3.9` 的 `ESP_SR` 库、预编译 SR 库、Kconfig 与模型打包脚本；本项目配置标注其版本关系，但本次未下载或编译检查该归档。
2. ESP-TTS 是否能在**当前** Arduino + pioarduino 组合中仅靠 `lib_deps` / `build_flags` 成功链接；乐鑫资料只给出 IDF component API，未给出该组合的官方路径。
3. ESP-TTS 文档中的旧 `spi_flash_*` mmap 类型名在 Arduino 打包的 IDF 5.5.4 头文件中是否有兼容别名；应在独立 POC 编译时确认并采用 IDF 5.5.4 当前 `esp_partition_*` API。
4. 最终 `srmodels.bin` 的体积、正式“你好佑伊”WakeNet 模型可得性、TTS 选定音色大小，以及它们与当前双 OTA/LVGL 文件系统的最终分区方案；这些都依赖尚未选择或尚未取得的模型和实际二进制。
5. 某一具体 I2S DMA payload buffer 能否位于 PSRAM。官方已确认 descriptor 必须内部 RAM、PSRAM 有带宽/cache 限制，但没有对本项目 I2S 配置给出通用保证，必须真机测量。
6. ADF 与 Arduino 是否可通过非官方 CMake/PlatformIO 注入方式共存；未查到乐鑫支持声明，且不应以能凑合构建替代受支持架构。

## 来源总表

- [ESP-SR 组件注册页](https://components.espressif.com/components/espressif/esp-sr)
- [ESP-SR 官方仓库与 manifest](https://github.com/espressif/esp-sr)
- [ESP-SR 模型分区文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/flash_model/README.html)
- [ESP-SR 资源基准](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/benchmark/README.html)
- [ESP-TTS 官方文档](https://docs.espressif.com/projects/esp-sr/zh_CN/latest/esp32s3/speech_synthesis/readme.html)
- [Arduino-ESP32 3.3.9 `ESP_SR`](https://github.com/espressif/arduino-esp32/tree/3.3.9/libraries/ESP_SR)
- [ESP-Skainet 官方仓库](https://github.com/espressif/esp-skainet)
- [ESP-ADF `release/v2.x`](https://github.com/espressif/esp-adf/tree/release/v2.x)
- [ESP-IDF 5.5.4 S3 外部 RAM 指南](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-guides/external-ram.html)
- [ESP-IDF 5.5.4 分区 API](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/storage/partition.html)
