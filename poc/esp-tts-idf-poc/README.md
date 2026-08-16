# ESP-TTS 隔离 IDF POC

这是 YOY 的一次性原生 ESP-IDF POC。它独立验证 ESP32-S3-N16R8 上的 ESP-TTS、`voice_data`、
I2S1/MAX98357A 与 GPIO18；它不是 PlatformIO 环境、不会加入 `aicube`，也不包含 OTA、
文件系统、ESP-SR `model`、WakeNet/AFE/MultiNet、ESP-Skainet 或 ESP-ADF。

> 真机刷写、听音、GPIO18 停止和回刷只由用户在单独授权后执行。本工程没有上传脚本或上传命令。
>
> **当前真机状态（2026-08-16）**：POC 验收全部完成并判定通过。固定中文文本完整播放
> （`COMPLETED blocks=184`）、真实按钮播放中停止（`STOPPED blocks=13 source=gpio18`）、
> FIRST_PCM 延迟 38ms 均已在真机验证；面包板为行连通型，按钮按「18→C26、GND→H28、
> 按钮跨 D/G 第 26/28 排」接线可用。`aicube` 已回刷并验证正常：屏幕点亮、WiFi/采集器
> 连接、唤醒监听、串口 `p` 触发的提示音（`PCM=68192 bytes`）均可工作。工单 03 已关闭。

## 已锁定的输入

| 输入 | 锁定值 | 记录位置 |
| --- | --- | --- |
| ESP-IDF | `5.5.4` | 本文与构建环境检查 |
| POC 构建版本 | `0.1.0-poc01` | 根 `CMakeLists.txt` 的 `PROJECT_VER` |
| 目标 | `esp32s3` / N16R8 / 16 MiB QIO Flash / 8 MiB OPI PSRAM | `sdkconfig.defaults` |
| ESP-SR | `espressif/esp-sr` 精确 `2.5.0` | `main/idf_component.yml`、`dependencies.lock` |
| voice-data 分区 | `data,fat,voice_data` / `3892 KiB`（4 KiB 扇区对齐） | `partitions.csv` |
| 语音集 | `xiaole` / `esp_tts_voice_data_xiaole.dat` / 2,938,039 bytes / `e4aaadc1566b984e3ffc47f654ff52ed3fb8f5af420ffb187bd8a8741706d382` | `voice_data/voice_data.lock.json`、`main/voice_data_contract.h` |
| 固定文本 | `你好，我是佑伊。端侧语音合成播放验证开始。` | `main/main.c` |
| PCM / 功放 | 16 kHz、16-bit；I2S1 BCLK=15、LRC=16、DIN=17 | `main/main.c`、`main/tts_playback_idf.c` |
| 停止按钮 | GPIO18 上拉、低电平按下、轮询输入 | `main/main.c`、`main/tts_playback_idf.c` |

`dependencies.lock`、`voice_data/voice_data.lock.json` 与 `main/voice_data_contract.h` 是验收制品，
不得被 `.gitignore` 忽略。后两者的大小和 SHA-256 必须保持一致：Python 工具在构建机验证源
二进制和 JSON 锁，固件在真机对 mmap 的 flash 区域重新计算 SHA-256 后才创建 TTS voice set。

## 原生构建（不刷写）

1. 安装并激活 **ESP-IDF 5.5.4**，确认 `idf.py --version` 输出 `ESP-IDF v5.5.4`。
2. 进入本目录并初始化目标：

   ```bash
   . "$IDF_PATH/export.sh"
   idf.py set-target esp32s3
   idf.py reconfigure
   idf.py build
   ```

3. 确认 Component Manager 已生成 `dependencies.lock`，其中直接依赖必须为
   `espressif/esp-sr` `2.5.0`。
4. 用该锁定组件下载的 `xiaole` voice-data 校验 JSON 锁和固件 C 契约：

   ```bash
   python3 tools/verify_voice_data.py \
     --input managed_components/espressif__esp-sr/esp-tts/esp_tts_chinese/esp_tts_voice_data_xiaole.dat \
     --voice-set xiaole \
     --lock voice_data/voice_data.lock.json
   ```

   只有需要**有意识地同步**新语音集时才使用 `--write-lock`。该命令不会修改
   `main/voice_data_contract.h`；先审查并同步 C 契约的大小与 SHA-256，再重新运行默认校验。
   语音集必须以锁定 SHA-256 写入 `voice_data`，不得以名称相同但未经校验的二进制代替。

## POC 播放行为

`app_main()` 只完成 GPIO18、I2S1 和资源摘要的板级初始化，随后调用唯一的播放 seam：
`tts_playback_run_fixed_text()`。该模块在整个 TTS 使用期内持有 `voice_data` mmap、voice set、
TTS handle 和 I2S TX 状态；调用方不接触 ESP-TTS stream、PCM 分块或 I2S 写入细节。

播放顺序如下：

1. 查找 `data,fat,voice_data`，验证容量，mmap 锁定的资源长度并计算 SHA-256。
2. 初始化 `xiaole` voice set 和 TTS handle，解析固定 UTF-8 中文文本。
3. 启用 I2S1；将 ESP-TTS 返回的 16-bit 单声道样本分块复制为 L/R 立体声后写给 MAX98357A。
4. 每个 PCM 分块边界轮询 GPIO18。按键只请求状态机停止；播放模块停止获取新 PCM、reset TTS
   stream、停用 I2S 并释放资源后才报告 `STOPPED`。
5. 自然结束后同样停用 I2S、释放资源并报告 `COMPLETED`。分区、哈希、TTS、PCM 或 I2S 错误
   均报告 `ERROR`，不会伪装为播放完成。

每个会话会记录单调递增的 `session_id`、文本 UTF-8 字节数、分区地址/容量、资源快照以及
`STARTED`、`FIRST_PCM`、`COMPLETED`、`STOPPED` 或 `ERROR`。`FIRST_PCM` 含从 `STARTED`
到第一次成功 I2S 写入的延迟；ESP-IDF 日志时间戳可用于审计开始、停止和终态。

## 主机状态测试

播放状态机与硬件解耦，覆盖正常完成、开始前停止、一次停止、待停止时重复请求、终态请求、失败
资源释放和终态不可重启：

```bash
cc -std=c11 -Wall -Wextra -Werror \
  -Imain main/playback_session.c test/test_playback_session.c \
  -o /tmp/test-esp-tts-playback-session
/tmp/test-esp-tts-playback-session
```

## 主固件回归

POC 不修改 `firmware/platformio.ini` 或 `firmware/src/`。验证隔离性时，从 `firmware/` 执行：

```bash
./.venv-pioarduino/bin/pio run -e aicube
```

该命令只编译，不刷写。

## 用户手动真机验收（不由本工程执行）

写入 POC 的 bootloader、分区表、factory app 或 `voice_data` 会改变设备 Flash 布局。执行前先保存
可复建的 `aicube` 版本和当前分区信息；完成后必须手动刷回原分区与 `aicube`。

1. 确认目标设备是 ESP32-S3-N16R8，MAX98357A 仍为 BCLK=15、LRC=16、DIN=17，GPIO18 按下为低。
2. 使用经上方校验的 `esp_tts_voice_data_xiaole.dat` 写入 POC 的 `voice_data` 分区，并记录串口的
   Flash/RAM/PSRAM、分区、hash 和会话事件日志。
3. 听取固定文本，确认 `STARTED`、`FIRST_PCM` 与 `COMPLETED`，且没有持续噪音或死锁。
4. 在播放中按 GPIO18，并在停止待处理、停止完成、自然完成后三种时机重复按键；确认只出现一次
   `STOPPED`，无残音、二次释放或错误成功报告。
5. 手动刷回原 `aicube`，重新构建后验证既有提示音和喇叭诊断音仍可播放。

在这些实测记录齐全之前，工单 02/03 保持 `ready-for-agent`；不得将 POC 标记为真机通过或作为
主固件迁移完成的依据。
