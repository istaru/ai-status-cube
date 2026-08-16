# ADR-0008：ESP-TTS 先行独立 IDF POC，再决定主固件迁移

日期：2026-08-15  
状态：已确认（用户拍板）

## 背景

ADR-0007 已确定 YOY 的 TTS 全量在端侧使用 ESP-TTS。但最新兼容性调研表明：

- ESP-TTS 属于 ESP-SR 的 ESP-IDF component API；Arduino Core 3.3.9 内置的
  `ESP_SR` 包装未暴露 ESP-TTS API；
- 当前 `framework = arduino` 的 pioarduino 55.03.39 没有乐鑫官方确认的 ESP-TTS
  直接接入路径；
- `voice_data` 与 ESP-SR 的 `model` 必须使用不同分区，且会与双 OTA、文件系统和
  Flash mmap 窗口共同竞争 16 MB Flash 资源。

因此，直接在已稳定的 Arduino 主固件中试错会把构建模型、分区、语音集、I2S 播放和
LVGL/网络回归混为一个故障面。

## 决策

1. **先建立一次性的、隔离的原生 ESP-IDF 5.5.4 ESP-TTS POC。** POC 不修改
   `firmware` 主固件，不改变当前 Arduino/pioarduino 构建，不修改生产分区表，也不
   自动刷写真机。
2. **POC 使用最小独立分区。** 仅含单一 factory App 与独立的 `data,fat,voice_data`
   分区；不预先纳入 OTA、文件系统、ESP-SR `model` 或 ESP-ADF。
3. **POC 的严格通过门槛如下：**
   - 可重复构建；
   - `voice_data` 可映射并完成 ESP-TTS 初始化；
   - 固定中文文本产出 16 kHz / 16-bit / 单声道 PCM；
   - PCM 经既有 I2S1、MAX98357A 和喇叭清晰播放；
   - GPIO18 可停止播放，停止后无残音、死锁或卡死；
   - 记录首段 PCM 时间、Flash、内部 RAM、PSRAM 和最大连续块。
4. **POC 是一次性验证工程。** 正式迁移不直接复制其目录或构建配置，只复用通过的
   接口契约、日志字段、资源数据和验收结论。
5. **只有 POC 通过严格门槛后，才编写并审批主固件迁移规格。** 该规格将以
   “ESP-IDF 主导、Arduino 作为 component”为候选正式构建形态，并在真实 app、语音集、
   SR 模型与 OTA 策略均量测完成后确定项目专用分区表。POC 不通过则保留当前
   Arduino + 固定提示音 + MicroTFLite 主链路。

## 理由

- 用受官方支持的 ESP-IDF component 形态验证 ESP-TTS，避免把未经验证的依赖注入
  Arduino-only 构建图；
- 最小 factory 分区将 TTS、语音集 mmap 与 I2S1 播放的故障面隔离，避免双 OTA 容量
  决策阻塞组件可用性验证；
- I2S1、MAX98357A 和 3523 喇叭已有真机通路；GPIO18 的固件轮询输入已实现，但当前样机
  尚未接入实体按钮，因此停止验收仍是明确的未完成门槛；
- 通过后再迁移，使生产固件只承担一次结构性改变，而不是同时承担探索和交付风险。

## 后果与边界

- ESP-TTS 的正式接入会晚于单纯在当前 Arduino 项目中试接，但获得明确的构建、分区和
  回退边界；
- POC 刷写仅由用户在后续单独确认后执行；刷写前必须保留当前可工作的分区表、应用镜像
  和串口日志；
- 本决策不替换 ADR-0007 的“全量端侧 TTS”产品方向，只取代其“可直接在当前
  Arduino/PlatformIO 主工程接入”的实现假设；
- ESP-SR WakeNet/AFE 与 ESP-ADF 仍为独立后续验证项，不得在 POC 中一并引入。

## 参考

- [ESP-TTS、ESP-SR 与 ESP-ADF 兼容性调研](../调研/调研-ESP-TTS-ESP-SR-ESP-ADF兼容性.md)
- [ADR-0007：TTS 全量端侧 ESP-TTS](./0007-TTS全量端侧ESP-TTS.md)
- [YOY 开源组件复用实施方案](../实施方案%20-%20YOY开源组件复用.md)
