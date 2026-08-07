# 调研：ESP-SR 在当前 ESP32-S3 项目中的可用性

> 调研日期：2026-08-06
> 官方基线：ESP-SR `2.4.7`，仓库提交 `2f8c4b0`。本文只引用乐鑫官方仓库、文档、组件清单、模型清单与示例。

> 迁移状态（2026-08-07）：已将项目切换到 pioarduino `55.03.39`，对应 Arduino Core `3.3.9` / ESP-IDF `5.5.4`；主固件及 `tonetest`、`mictest`、`tflitetest` 均已成功编译，尚未刷入真机。

## 结论

ESP-SR **支持当前 ESP32-S3 N16R8 硬件，但不能直接作为普通 Arduino/PlatformIO 库加入迁移前的旧固件**。迁移前工程使用 Arduino Core 2.0.17、ESP-IDF 4.4.7；ESP-SR 2.4.7 的组件清单要求 ESP-IDF `>=5.0`。当前已完成底层框架升级，下一阶段才是模型分区、ESP_SR 接口和 WakeNet 推理层接入。[官方组件清单](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/idf_component.yml)

对于当前单麦克风项目，可以先使用新版 Arduino-ESP32 内置的 `ESP_SR` 包装库做最小验证；若迁移到原生 ESP-IDF，则优先采用“直接调用 WakeNet”路线，不必一开始就引入完整 AFE。单麦克风、只需要唤醒时直接使用 WakeNet，可减少内存和 CPU 开销；需要 AEC、降噪或播放时唤醒时再使用 AFE。[官方 Arduino ESP_SR 示例](https://github.com/espressif/arduino-esp32/blob/master/libraries/ESP_SR/examples/Basic/Basic.ino)、[官方唤醒示例](https://github.com/espressif/esp-skainet/tree/master/examples/wake_word_detection)

## 1. 支持芯片与 ESP-IDF 版本

- ESP-SR 顶层构建文件包含 ESP32、ESP32-S2、ESP32-S3、ESP32-S31、ESP32-P4、ESP32-C3、ESP32-C5 和 ESP32-C6 的预编译库入口；不同算法的可用芯片范围并不完全相同。[官方 CMake 清单](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/CMakeLists.txt)
- ESP32-S3 是 WakeNet9/WakeNet9l、AFE 和 MultiNet 的正式支持目标，适合当前 N16R8 硬件。[官方总览](https://github.com/espressif/esp-sr/tree/2f8c4b0459db5bbb39abd77adae27962d6d94bcb#readme)
- ESP-SR 2.4.7 要求 ESP-IDF `>=5.0`；变更记录说明 2.4.1 开始实验性支持 ESP-IDF 6.0。[官方组件清单](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/idf_component.yml)、[官方变更记录](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/CHANGELOG.md)
- 当前项目已切换到 ESP-IDF 5.5.4，满足最新版 ESP-SR 的最低版本要求；尚未添加 ESP-SR 组件或刷写模型分区。

## 2. Arduino 与 PlatformIO 接入情况

- ESP-SR 的原生集成形态是 ESP-IDF 组件：使用 `idf_component.yml` 管理依赖、Kconfig 选择模型、CMake 链接预编译库并生成模型镜像。[官方组件清单](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/idf_component.yml)、[官方构建文件](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/CMakeLists.txt)
- 最新 Arduino-ESP32 已内置官方 `ESP_SR` 包装库及 `Basic.ino` 示例，支持把 16 kHz、16 位 I2S 麦克风数据交给唤醒词和命令词识别。因此在新版 Arduino 核心中不必从零封装底层 C 接口。[官方 Arduino 库清单](https://github.com/espressif/arduino-esp32/blob/master/libraries/README.md)、[官方 ESP_SR 示例](https://github.com/espressif/arduino-esp32/blob/master/libraries/ESP_SR/examples/Basic/Basic.ino)
- 迁移前项目安装的是 Arduino Core 2.0.17（ESP-IDF 4.4.7），其中没有 `ESP_SR` 库；当前已通过 pioarduino `55.03.39` 切换到 Arduino Core 3.3.9（ESP-IDF 5.5.4），后续可以接入新版 Arduino 的 `ESP_SR` 包装库。
- 官方文档也提供手工生成、刷写 `srmodels.bin` 的方法；使用自定义模型时仍需处理模型分区和打包。[官方模型加载文档](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/flash_model/README.html)
- ESP-SR 官方资料没有针对当前这套 PlatformIO 配置的一键接入示例，所以不能只在现有 `lib_deps` 中添加仓库地址。[官方 WakeNet 示例](https://github.com/espressif/esp-skainet/tree/master/examples/wake_word_detection/wakenet)

## 3. 中文预训练词与自定义中文唤醒词

官方 WakeNet9/WakeNet9l 已包含大量中文或中英混合唤醒词，例如：`Hi 乐鑫`、`你好小智`、`你好喵伴`、`小爱同学`、`你好小鑫`、`小美同学`、`小龙小龙`、`喵喵同学`、`你好小益`、`你好小安`、`你好小瑞`、`嗨小欧`、`嗨小象`、`你好星宝`等；完整名称和模型标识以官方清单为准。[官方预训练模型清单](https://github.com/espressif/esp-sr/tree/2f8c4b0459db5bbb39abd77adae27962d6d94bcb#wake-word-engine)、[官方 Kconfig 模型清单](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/Kconfig.projbuild)

当前需要的“佑伊 / 你好佑伊 / 佑伊你好 / Hi 佑伊”没有完全匹配的官方预训练模型；“你好小益”等近似文本不能视为等价模型。

官方提供两种定制途径：

1. **社区 TTS 模型申请**：TTS Pipeline V3 支持中文，可在官方议题提交唤醒词；模型公开、非独占，与 ESP-SR 使用相同许可。官方目前要求申请者提供正在进行的项目及简介，或申请获得超过五个赞。[官方社区模型申请](https://github.com/espressif/esp-sr/issues/88)
2. **乐鑫付费定制服务**：可由客户提供至少 20,000 条合格语料，也可由乐鑫收集语料；训练优化通常在语料准备完成后需要两到三周，并收费。单个 WakeNet 模型最多支持五个唤醒词，官方建议唤醒词通常由 3～6 个发音符号组成。[官方定制流程](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html)

ESP-SR 仓库没有公开 WakeNet 的完整自助训练代码或训练工具链；它公开的是推理组件、预编译库和模型。因此“自己本地训练后直接导出 WakeNet”不是官方开放流程。[官方仓库](https://github.com/espressif/esp-sr)

“佑伊”只有两个中文音节，误唤醒风险较高。乐鑫官方维护者也明确指出，单音节和双音节短语更难降低误触发率，并建议选择 3～5 音节；因此“你好佑伊”比单独“佑伊”更适合作为主唤醒词。[官方讨论](https://github.com/espressif/esp-sr/issues/88)

## 4. 授权与商业限制

- ESP-SR 使用 `ESPRESSIF MIT License`，允许免费使用、修改、分发和商业使用，但许可限定为运行在乐鑫产品上；当前 ESP32-S3 满足这一条件。[官方许可证](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/LICENSE)
- 官方社区 TTS 唤醒模型与 ESP-SR 使用相同许可，可免费商业使用，但属于公开、非独占模型。[官方社区模型说明](https://github.com/espressif/esp-sr/issues/88)
- 软件许可不授予唤醒词涉及的商标或品牌权利。商业使用前必须确认自己拥有“佑伊”等名称的合法权利或授权；官方也建议注册并保护自己的唤醒词商标。[官方模型与商标声明](https://github.com/espressif/esp-sr/tree/2f8c4b0459db5bbb39abd77adae27962d6d94bcb#wake-word-engine)
- 付费定制的价格和交付时间取决于唤醒词数量及量产规模，需要联系乐鑫销售确认。[官方定制流程](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html)

## 5. 资源与音频格式

- WakeNet 输入要求为 16 kHz、单声道、16 位有符号 PCM；当前麦克风链路把 I2S 32 位采样转换成 16 位 PCM 后可以满足输入格式。[官方 WakeNet 文档](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/README.html)
- AFE 输入同样为 16 kHz、16 位有符号 PCM，多通道数据必须按通道交错排列；`M` 表示麦克风、`R` 表示播放参考、`N` 表示未使用通道。[官方 AFE 文档](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/audio_front_end/README.html)
- ESP32-S3 上，官方基准中的 WakeNet9 双通道配置约占 16 KB 内部 RAM、324 KB PSRAM，每 32 ms 帧平均运行约 3 ms；三通道配置约占 20 KB 内部 RAM、347 KB PSRAM，每帧约 4.3 ms。[官方资源基准](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/benchmark/README.html)
- 完整单麦克风加播放参考的 AFE 语音识别流水线约需 49～60 KB 内部 RAM和 740～776 KB PSRAM；双麦克风方案超过 1.1 MB PSRAM。当前 8 MB PSRAM 硬件有容量，但仍需与屏幕、LVGL、网络和录音缓冲共同做真机压力测试。[官方资源基准](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/benchmark/README.html)
- 官方要求新增名为 `model` 的数据分区，示例建议预留约 6000 KB，并把选中的模型打包为 `srmodels.bin` 后刷入该分区。[官方模型加载文档](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/flash_model/README.html)

## 6. 从当前 microWakeWord 固件迁移所需改动

建议先做“单麦克风 + 直接 WakeNet”的最小迁移：

1. 将底层构建环境升级为 ESP-IDF 5.x 兼容方案，引入 ESP-SR 组件；保留 Arduino API 需要额外验证，不能假定现有纯 Arduino 构建可继续工作。[官方组件清单](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/idf_component.yml)
2. 新增自定义分区表中的 `model` 分区，通过 Kconfig 选择 WakeNet 模型并生成、刷写 `srmodels.bin`。[官方模型加载文档](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/flash_model/README.html)
3. 删除当前 MicroTFLite、microWakeWord 特征前端、TFLite 模型头文件和下载脚本；改用 `esp_srmodel_init()`、`esp_wn_handle_from_name()`、`create()`、`get_samp_chunksize()` 与 `detect()`。[官方 WakeNet 接口测试](https://github.com/espressif/esp-sr/blob/2f8c4b0459db5bbb39abd77adae27962d6d94bcb/test_apps/esp-sr/main/test_wakenet.cpp)
4. 保留现有 16 kHz 单声道 16 位 PCM 转换，但必须按 WakeNet 返回的块大小持续送入，不能继续使用 microWakeWord 的 10 ms 特征窗口和现有概率门限。[官方 WakeNet 文档](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/README.html)
5. WakeNet 检测成功后继续复用现有“切换 AI 对话页、播放提示音、录音并上传 daemon”的业务链路；只替换唤醒检测层。
6. 若后续需要设备播放声音时仍能唤醒，再迁移到 AFE，并把麦克风 `M` 与喇叭播放参考 `R` 组成交错输入以启用 AEC。[官方 AFE 文档](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/audio_front_end/README.html)

## 建议决策

- **短期验证 ESP-SR**：先用官方现成中文模型在独立 ESP-IDF WakeNet 示例中验证当前麦克风和 ESP32-S3 硬件，不立即改动主固件。[官方 WakeNet 示例](https://github.com/espressif/esp-skainet/tree/master/examples/wake_word_detection/wakenet)
- **获得“佑伊”模型**：优先向官方社区 TTS 流程申请一个同时覆盖四种表达的中文模型；若产品需要独占模型和更高准确率，再走付费定制。[官方社区模型申请](https://github.com/espressif/esp-sr/issues/88)、[官方定制流程](https://docs.espressif.com/projects/esp-sr/en/latest/esp32s3/wake_word_engine/ESP_Wake_Words_Customization.html)
- **是否替换 microWakeWord**：ESP-SR 的硬件适配和商用许可更直接，但构建迁移成本明显高于更换一个 microWakeWord 模型。只有拿到可用的“佑伊”WakeNet 模型并通过独立真机验证后，才建议替换主固件中的 microWakeWord。
