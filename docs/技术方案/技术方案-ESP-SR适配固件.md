# 技术方案：ESP-SR 替换 microWakeWord 适配固件

> 目的：记录如果要把现有固件从 microWakeWord/TFLite 唤醒词切换成 ESP-SR/WakeNet，
> 需要改造哪些内容、模型从哪里来、验证路径是什么。
> 状态：方案整理，未实施。实际是否切换，取决于是否拿得到可用的「佑伊/你好佑伊」WakeNet 模型。

## 1. 关键结论

**当前固件继续用 microWakeWord，自训唤醒词在 Google Colab 里做。**

`https://github.com/espressif/esp-sr` 不能作为 microWakeWord 训练流程的第一步替代地址。
它是乐鑫的 ESP-IDF 推理组件仓库，提供 WakeNet/AFE/MultiNet/ESP-TTS 等模型和运行时，
官方没有公开 WakeNet 的完整自助训练代码。你想在 Colab 自训并应用到本固件，仍然要走
`microWakeWord` 的 `.tflite` 训练链路。

换 ESP-SR 是**另一套技术路线**：

- 训练产物不是 `.tflite`，而是 `srmodels.bin`；固件加载方式不同。
- 模型来源主要是：官方预训练词、官方社区 TTS 申请、乐鑫付费定制。
- 没有拿到 WakeNet 模型前，不建议把主固件换成 ESP-SR。

## 2. 两条路线对比

| 项目 | 路线 A：microWakeWord（当前方案） | 路线 B：ESP-SR/WakeNet |
|---|---|---|
| 训练 | Google Colab 官方 notebook 自训 | 官方没有公开 WakeNet 训练工具链，不能自己 Colab 训练 |
| 产物 | `nihaoyouyi.tflite` / `youyiyouyi.tflite` | `srmodels.bin` + `model` 分区 |
| 固件集成 | 已接入 `MicroTFLite`，改模型头文件即可 | 需要替换唤醒推理层，新增模型分区 |
| 「你好佑伊」 | 可按 Piper 中文音色放量自训 | 官方预训练没有；社区申请/付费定制才可能 |
| 商用许可 | microWakeWord 生态 Apache 2.0 路线，可自主训练 | ESP-SR 使用 ESPRESSIF MIT，模型公开/定制需确认名称权利 |
| 自定义词自由度 | 高，任意词可训 | 低，依赖官方申请或付费定制 |
| 交付周期 | 自训需半天到一天调参 | 社区申请不确定；付费定制通常数周 |

## 3. 你要去 Colab 自训，就先不换 ESP-SR

你现在的诉求是「我按照你的步骤去 Google Colab 上训练」。这意味着请先继续路线 A：

1. 用新 Google 账号打开官方 notebook：
   `https://github.com/kahrendt/microWakeWord/blob/main/notebooks/basic_training_notebook.ipynb`
   → Open in Colab。
2. 旧账号创建的私有 notebook 副本无法直接继承，重新从官方 notebook 复制。
3. 按 `docs/技术方案/技术方案-中文唤醒词训练指南.md` 执行：
   - 安装依赖并重启；
   - 换 Piper 中文音色 `huayan` / `chaowen` / `xiao_ya`；
   - 先试听「你好佑伊」；
   - 放量生成正样本；
   - 生成易混负样本；
   - 下载增强音频；
   - 扫描坏 wav；
   - 生成特征；
   - 训练、看指标、导出 `.tflite`。
4. 模型导出后替换进固件，见训练指南第六节，不需要碰 ESP-SR。

换句话说：**只要你还要去 Google Colab 训练，结论就不是「换 esp-sr」，而是继续 microWakeWord。**
本方案只作为以后若真改到 ESP-SR 时的工作底板。

## 4. 换 ESP-SR 的前置条件和边界

### 4.1 当前已满足的硬件/底层条件

- 板子：ESP32-S3 N16R8，16 MB Flash + 8 MB PSRAM。
- 构建环境：`platformio.ini` 已切换到 pioarduino `55.03.39`，对应 Arduino Core 3.3.9 /
  ESP-IDF 5.5.4，满足 ESP-SR 2.4.x 需要 ESP-IDF `>=5.0` 的要求。
- 麦克风路径：当前已是 16 kHz / 16 bit / 单声道 PCM，WakeNet 输入格式能对上。

### 4.2 还没解决的关键点

- ESP-SR 原生是 ESP-IDF 组件，PlatformIO/Arduino 下没有本仓库现成的一键接入示例。
- 最新 Arduino-ESP32 内置有 `ESP_SR` 包装库，但需要先独立验证它在当前 pioarduino 构建里可编译、可链接、可加载模型分区。
- WakeNet 模型只能从官方预训练/社区申请/付费定制获取；「你好佑伊」没有现成官方模型。

## 5. 模型来源选型

### 5.1 官方预训练模型

适合先趟通 ESP-SR 接入流程，不适合直接满足正式唤醒词：

- 官方 WakeNet9/9l 有许多中文预训练词，如「Hi 乐鑫」「你好小智」「小爱同学」「你好小鑫」
  等，但**没有「你好佑伊」或「佑伊」**。
- 先用一个官方中文词做真机链路验证，别把「你好小智」当成正式词长期用。

### 5.2 社区 TTS 模型申请

乐鑫官方有 TTS Pipeline V3 中文模型申请流程：

- 入口：`https://github.com/espressif/esp-sr/issues/88`。
- 可能要求提供正在进行的项目及简介，或申请获得 5 个以上点赞。
- 产出模型属于公开、非独占，和 ESP-SR 同许可。
- 不确定等待周期，不能作为短期强制项。

### 5.3 付费定制

如果产品需要稳定唤醒和独占词，可走乐鑫付费定制：

- 需要提供至少 20,000 条合格语料，或由乐鑫收集语料。
- 训练优化通常在语料准备完成后需要两到三周，收费。
- 付费定制前先确认「佑伊」相关名称权利/商标，避免商业风险。

## 6. 固件适配改造范围

### 6.1 新增模型分区

ESP-SR 需要把模型打包成 `srmodels.bin` 烧进名为 `model` 的数据分区。
官方示例建议预留约 6000 KB，但实际大小以最终模型为准。

当前 PlatformIO 使用官方默认分区表：

```text
# Name,   Type, SubType, Offset,  Size, Flags
nvs,      data, nvs,     0x9000,  0x5000,
otadata,  data, ota,     0xe000,  0x2000,
app0,     app,  ota_0,   0x10000, 0x640000,
app1,     app,  ota_1,   0x650000,0x640000,
spiffs,   data, spiffs,  0xc90000,0x360000,
coredump, data, coredump,0xFF0000,0x10000,
```

改造时要新建项目专用分区 CSV，不要直接覆盖 PlatformIO 内置模板。示例思路：

```text
# 仅示意，需按当前固件实际占用、OTA 槽位和最终模型大小重新排布
nvs,      data, nvs,     0x9000,  0x5000,
otadata,  data, ota,     0xe000,  0x2000,
app0,     app,  ota_0,   0x10000, 0x600000,
app1,     app,  ota_1,   0x610000,0x600000,
model,    data, spiffs,  0xc10000,0x300000,
spiffs,   data, spiffs,  0xf10000,0x0E0000,
coredump, data, coredump,0xff0000,0x10000,
```

具体 SubType、Offset、Size 必须按 ESP-SR 官方 `flash_model` 文档和 PlatformIO
实际烧录行为校准；首次验证建议在独立测试工程里先烧一次，不要直接改主固件后盲刷。

### 6.2 构建配置 `firmware/platformio.ini`

- 为 `aicube` 环境增加专用分区文件，例如 `board_build.partitions = partitions_esp_sr_16MB.csv`。
- 确认能否直接使用 Arduino-ESP32 内置 `ESP_SR` 库；不能就用自定义构建脚本把 ESP-SR
  作为 ESP-IDF 组件注入。
- `lib_deps` 中移除或保留 `MicroTFLite` 取决于是否仍需要 TFLite；若唤醒层全换 WakeNet，
  主固件可不再依赖 `johnosbb/MicroTFLite`。

### 6.3 唤醒来源下载脚本 `firmware/tools/fetch_wake_model.py`

当前脚本读取 `daemon/wake_word/nihaoyouyi.json` 和本地自训 TFLite，校验 SHA256 后生成
`src/voice/generated/nihaoyouyi_model.h`。该 microWakeWord 链路已通过真人真机验证。
切 ESP-SR 后：

- 模型不再是编译期数组头文件，而是运行期从 `model` 分区加载。
- 建议新增 `wake_model_bin.py` 或专门脚本，负责下载/校验/打包 `srmodels.bin`，
  而不是直接改写 TFLite fetch 脚本。
- 前期拿到官方社区模型或预训练模型后，先人工按乐鑫文档打包刷分区；跑通后再考虑自动化。

### 6.4 唤醒推理层 `firmware/src/voice/voice_wake_model.h` / `.cpp`

推荐保留对外接口不变，减少对上层业务链路的改动：

```text
bool begin();
void reset();
bool feed(const int16_t *samples, size_t sampleCount, uint32_t nowMs);
bool ready() const;
uint8_t lastProbability() const;
```

内部实现替换成 WakeNet：

- 删除 TFLM include、MicroFrontend、`kTensorArenaSize`、`1x3x40` 特征历史和 `featureToInt8`。
- 改为 `esp_srmodel_init()` / `esp_wn_handle_from_name()` / `create()` /
  `get_samp_chunksize()` / `detect()`。
- `feed()` 不再每 10 ms 喂一帧特征，而是按 WakeNet 返回的采样块大小持续送入 PCM。
- `lastProbability()` 语义从「0~255 概率」改成「0 未命中 / 255 命中」，或改成新增
  `bool lastDetected()`，避免误导上层。
- 当前门控参数为阈值 247、窗口 5、冷却 1500ms，是按 microWakeWord 概率输出设计的。WakeNet
  本身有检测事件语义，是否还要套外部门控要做一次真机验证；不要默认沿用。

### 6.5 上层业务链路保持不变

以下内容**不需要跟着换**：

- 唤醒成功后切 AI 对话页/聆听状态；
- 提示音；
- 录音缓冲；
- 上传 `/audio` 给 daemon；
- TCP 文本下行、屏显状态、ESP-TTS 播放。

改造边界是「唤醒检测层」，不是「语音产品链路」。

## 7. 实施步骤（如果最终决定换 ESP-SR）

1. **独立验证 WakeNet 编译器/硬件**：新建 `hwtest/wakenet/` 或等价测试工程，
   用官方中文预训练词在 ESP32-S3 上跑通 I2S 麦克风采集 → WakeNet detect。
   这一步不改主固件。
2. **确认平台集成方式**：在独立工程里验证 Arduino-ESP32 `ESP_SR` 库、ESP-IDF 组件
   或自定义 CMake 三选一哪种在当前 pioarduino 下最稳。
3. **排新分区表**：按模型大小和现有 OTA 双槽排 `model` 分区，先在测试工程中刷分区、
   能正常 `esp_srmodel_init()`。
4. **改造主固件**：接入 WakeNet 推理层，替换 `voice_wake_model.cpp/h`，调整
   `fetch_wake_model.py` 和 `platformio.ini`。
5. **用官方预训练词真机验收链路**：唤醒 → 提示音 → 录音上传 → daemon 收音频。
6. **换正式「你好佑伊」模型**：等社区申请或付费定制拿到 WakeNet 模型后再换，
   重复第 5 步验收。
7. **压测和调优**：误唤醒、唤醒率、PSRAM/Flash 占用、播放时唤醒（如果接 AFE）。

## 8. 验收标准

| 项目 | 方法 | 通过线 |
|---|---|---|
| 编译 | macOS 上 `pio run -e aicube` | 成功 |
| 分区 | `model` 分区有 `srmodels.bin`，串口无模型加载错误 | 无错误 |
| 唤醒率 | 1~3 米、不同音量语速，每人说 20 次 | ≥ 18/20 |
| 多人 | 至少 2~3 人，每人 10 次 | 每人 ≥ 8/10 |
| 误唤醒 | 中文播客/电视 1 小时 | ≤ 1 次 |
| 链路闭环 | 唤醒 → 提示音 → `/audio` 201 | 每次必通 |

## 9. 风险

- **失去自训能力**：ESP-SR 没有公开 WakeNet 自助训练，不能像 microWakeWord 一样
  在 Colab 生成任意词模型。
- **获取「你好佑伊」周期不确定**：社区申请可能排队；付费定制贵且慢。
- **PlatformIO 集成不确定**：Arduino 包装库、原生组件、分区表都可能踩坑，必须先独立验证。
- **Flash 空间**：`model` 分区约数 MB，会挤压 OTA/spiffs；需要重新排布并压测。
- **行为变化**：WakeNet 的检测门控和 microWakeWord 不同，误唤醒/唤醒率要重新验收和调优。

## 10. 结论

如果你想现在就「去 Google Colab 训练」，请继续保持 microWakeWord，按
`docs/技术方案/技术方案-中文唤醒词训练指南.md` 执行。

本技术方案只在如下情况启用：已拿到官方社区 TTS 模型或付费定制的「你好佑伊」
WakeNet 模型，或你决定先接受一个官方预训练中文词，不再追求 Arbitrary 词自训。
