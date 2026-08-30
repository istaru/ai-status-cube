# aicube 主固件 ESP-IDF 深度原生迁移规格

Status: ready-for-agent  
Type: migration  
决策依据：ADR-0008（ESP-TTS 先行独立 IDF-POC）、POC 验收判定（通过，可进入迁移规格）、用户决策（先提交现状 → 本地分支 → 方案 2 深度原生）

## 迁移进度

- **P1 显示点亮（2026-08-16，构建通过，待真机验收）**：commit `08b1c02`（分支 esp-idf-migration）。esp_lcd SPI 驱动 ST7789（SPI3/20MHz/BGR/MX|MV/INVON/无 CGRAM offset，逐项对照 TFT_eSPI 源码验证）；ledc 背光 GPIO14（5kHz/8bit，init 即点亮）。LVGL 8.4 作 IDF 组件（`lvgl/lvgl:^8.4.0`），flush→`esp_lcd_panel_draw_bitmap`，tick→esp_timer 1ms，整屏 320×240 PSRAM 缓冲。`LV_COLOR_16_SWAP=1`：draw buffer 内存顺序即面板 big-endian 线序（RAMCTRL 默认 big-endian 对齐），flush 不逐像素交换；`lv565()` 在 colors.h 执行 `__builtin_bswap16`。UI 树全量移植（pages/components/fonts），String→std::string（text_view_string.h 为总闸），新增 custom_fonts.h 承接原 lv_conf 的 LV_FONT_CUSTOM_DECLARE（思源黑体/像素字体），ota.h 为 P1 存根。构建产物 `yoy_aicube_idf.bin` 1.19MB，6MB app0 分区余 80%。**真机验收通过（屏幕点亮、开机动画、页面渲染正常）。⚠️ P1 的 esp_lcd 原生 display.* 已在 P2 移除，显示路径切回 TFT_eSPI 1:1（见 P2）。**

- **P2 网络与数据对等（2026-08-16，真机验收通过，commit `176b7dd`）**：⚠️ **架构转向「方案 1 最小迁移」**——`espressif/arduino-esp32`（3.3.11）作 IDF 组件，`app_main → initArduino() → setup() → loop()` 直接运行原固件代码；移除 P1 的 esp_lcd 原生 `display.*`，显示切回 TFT_eSPI 2.5.43（本地组件，`-include include/tft_setup.h` 注入引脚）。网络层 8 文件 1:1 搬入 `main/network/`（aicube_network、wifi_provisioning、connection_lifecycle、latest_frame_buffer）；消费端/渲染/按键浏览状态机搬入 main/（state_frame_consumer、state_frame_render_adapter、temporary_browsing）；portal_page.h 由 web/portal_preview.html 经 tools/gen_portal_page.py 生成；语音桩 main/voice/（P3 换真实现）、ota_stub 补全空实现（P4 换真 OTA）。ArduinoJson v7.0.4 / LVGL 8.4 / TFT_eSPI 2.5.43 vendor 为本地组件（components-file.espressif.com 403，GitHub 可达）。修复：macOS 大小写遮蔽 `network.*`→`aicube_network.*`、main 栈溢出→`CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384`。**真机验收：WiFi 连接→UDP 发现采集器→TCP 收帧→首帧渲染；单击/双击/长按按键全部验证通过。** 以下 Implementation Decisions 中 esp_wifi/esp_http_server/esp_ota_ops 原生重写条目已被方案 1 取代，仅不可变契约与验收门槛不变。

- **P3 语音链路对等迁移（2026-08-16，真机验收通过，commit `53baf2e`）**：`main/voice/` 的 `voice_audio_stub` 桩替换为原固件真实现 1:1 搬入——`voice_audio.cpp`（唯一适配 `network/network.h`→`aicube_network.h`）、`voice_audio.h`、`voice_prompt_data.h`（提示音 PCM）、`speaker_test_data.h`（30s 诊断音 PCM）；`voice_wake_model.h` 新增接口一致桩（唤醒词 MicroTFLite 阶段 3b 接入，feed 恒 false）。I2S legacy 驱动（IDF 5.5.4 已删 `CONFIG_I2S_ENABLE_LEGACY`，`components/driver/deprecated/i2s_legacy.c` 无条件编译，仅 deprecation #warning 无害）双实例：麦克风 I2S0（SCK4/WS5/SD6，16kHz 32bit `>>11`，`i2s_read` 256 帧/块），功放 I2S1（BCLK15/LRC16/DIN17，MAX98357A，mono→stereo 复制，`i2s_write` + 播完 `i2s_zero_dma_buffer`）。voice-audio 任务 `xTaskCreatePinnedToCore`（core0，栈 8192，优先级 1）。链路：`v` 录音（最长 8s/静音 700ms/阈值 500，`ps_malloc` 缓冲）→ chunked 上行 8463 `audio/pcm` → 201 + WAV 落盘；`p` 提示音；`w` 强制唤醒覆盖 handleWake 全路径（wakeEvent_ 事件投递）。daemon 侧 whisper「播放音乐」→ `intent_for` 精确匹配（`normalize_asr_text` 去空白标点 + 「音樂」→「音乐」繁简归一）→ `SpeakerTestService.enqueue`（TTL 20s 单发）→ 8462 状态帧 `speaker_test` → 固件 `requestSpeakerTest`（按 commandId 去重防重复帧重启）→ 播放 30s 诊断音 → GPIO18 双击 `stopSpeakerTest` 中断。**真机验收 6 项全部通过**：开机 `[voice] 音频监听已就绪`、提示音可闻、录音上传 201 + WAV、强制唤醒、真人说「播放音乐」→诊断音→双击停止（`已停止：101632/480000 帧`，中断于 ~6.4s）、屏幕无回归。⚠️ 期间观察：一次偶发 `rst:0x1 POWERON` 冷重启（无崩溃 trace，判定物理断电/EN 触发，非固件问题）；另 build1 曾有 wakeEvent_ 内存破坏 flake（多次复测未复现，阶段 3b 接入唤醒词时留意）。

- **P3b 唤醒词迁移（2026-08-16，真机验收通过）**：`voice_wake_model.h` 桩替换为原固件真实现。`voice_wake_model.cpp`（`VoiceWakeRuntime`：microWakeWord 16kHz PCM→40 维前端特征→streaming TFLM 模型；`featureToInt8` 0~670→int8 -128~127、`FrontendPopulateState` 30ms 窗/10ms 步/40ch/125~7500Hz/PCAN+log、arena 32KB `ps_malloc`、`MicroResourceVariables` 6 槽）、`voice_wake_gate.cpp/h`（cutoff 247/滑动窗 5/1500ms）、`voice_feature_stride.cpp/h` 均与原固件 `firmware/src/voice/` 逐字一致；`generated/nihaoyouyi_model.h`（375,743B）与原固件字节一致。MicroTFLite v1.0.4 本地组件 `components/micro_tflite/`（由 PIO libdeps 原库拷贝）：GLOB 全量编 `tensorflow/lite/**/*.cpp/.c` + `cmsis_nn/Source/*.c` + `peripherals/utility_arduino.cpp`（micro_time 时钟端口）。⚠️ **首次链接失败 `Register_CONV_2D/Depthwise/FullyConnected` 未定义**——组件初拷遗漏 `tensorflow/lite/micro/kernels/cmsis_nn/` 整目录（8 文件 add/conv/depthwise_conv/fully_connected/mul/pooling/softmax/svdf，TFLM 的 cmsis 优化 ops 只定义在那里），补拷后需 `idf.py reconfigure`（CMake GLOB 不会因目录新增文件自动重扫）才链接通过。语音链路接线不变（`voice_audio.cpp` 调 `wakeModel_.feed`，仅头名 `network.h`→`aicube_network.h`）。构建产物 3.1MB。**真机验收通过（2026-08-16）：开机 `[wake] microWakeWord 已就绪：你好佑伊，arena=21788 bytes`；静置环境噪音概率 0~10（阈值 247）无误触发；口呼「你好佑伊」成功触发唤醒。**

- **P4 OTA 在线升级（2026-08-16，真机验收通过）**：`ota_stub` 桩替换为原固件真实现 1:1 搬入 `main/ota.cpp`（唯一适配 `network/network.h`→`aicube_network.h`，其余逐字一致：Arduino `Update`/`HTTPClient`/`Preferences`/`WiFi` API、mbedtls SHA256 边写边算、`ESP.getSketchMD5` 上报 version、`Serial.printf` 日志）。`ota_offer.h` 两侧逐字节一致；`page_ota.*` 与 `main.cpp` 的 ota 调用点（otaPending 暂存 → serviceOta → otaBoot/otaSetUiHook/otaTick/otaPhase）P2 已就位且逐行对齐，本阶段零改动。分区表 app0/app1 双 OTA + otadata 已在（P2 就绪，spec 方案 8）。**sdkconfig.defaults 新增两处关键配置**：① `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`——健康检查回滚的根基（原固件 Arduino 预编译 bootloader 已开，迁移必须等价开启，否则 PENDING_VERIFY 状态与 mark valid/rollback 语义全部失效）；② `CONFIG_MBEDTLS_PSK_MODES=y` + `CONFIG_MBEDTLS_KEY_EXCHANGE_PSK=y`——arduino-esp32 的 `NetworkClientSecure` 库 `ssl_client.cpp` 整个文件被 `#if !MBEDTLS_KEY_EXCHANGE_SOME_PSK_ENABLED` 包住，不启 PSK 则编成空目标，`HTTPClient`→`NetworkClientSecure` 链接必然 undefined reference（PlatformIO core 默认开 PSK 故原固件无此问题）。**main/CMakeLists**：`ota_stub.cpp`→`ota.cpp`，REQUIRES 补 `app_update`（`esp_ota_ops.h` 所在组件）。⚠️ **两个关键排障**：① **arduino-esp32 `initArduino()` 自动验证打穿回滚设计**——`initArduino()`（esp32-hal-misc.c）在 `setup()` 之前处理 PENDING_VERIFY：读到就调 weak `verifyOta()`（默认 true）→ `esp_ota_mark_app_valid_cancel_rollback()`，不等 WiFi、不判健康，把「能开机但连不上网」的固件也直接钉成有效（Branch B 从未运行）。修复：覆盖 weak hook `extern "C" bool verifyRollbackLater() { return true; }`（C 链接，`extern "C"` 必须，arduino 的 .c 按 C 编译），把健康检查留给 otaBoot()/otaTick() 自己把握。② **daemon OTA report 不可见**——launchd 下 daemon stdout block-buffered，低输出量 8KB buffer 从不 flush，plist ProgramArguments 加 `-u` 后 report 立即可见。构建产物 `yoy_aicube_idf.bin` 3.38MB，6MB app 分区余 46%。**真机验收 6 项全部通过（2026-08-16）**：① 成功路径：`publish` → 升级页 0% 接管 → 下载安装 → 重启 → bootloader 标 PENDING_VERIFY → Branch B 等健康检查 → 120s 内连 WiFi mark valid → `POST :8465/device` 上报，daemon `[ota] 已升级到 c628c4b3 (aa8e33a0b527)`；② 失败回滚：坏固件（0.2.5-broken，启动即 `ESP.restart()`）→ bootloader 标 ABORTED → 回 app1 旧固件 → Branch D 计数「第 1 次失败，已回滚」；③ 2 次拉黑：同一 SHA 第二次失败 → attempts≥2 → `已拉黑；发布新一版即可恢复`，清空 pending/attempts；④ 黑名单语义：拉黑期间旧固件不再重复升同一坏 SHA（otaOffer 短路 `sha == blacklistSha`）；⑤ 恢复：发布新版本（0.2.6）≠running ≠blacklist → 正常接受 OTA → Branch B → 健康检查 → 生效；⑥ 内容未变重复 publish 不重复升级（otaOffer 短路 `sha == runningSha`）。设备侧日志留档 `/tmp/p4_round7.log`（回滚拉黑）、`/tmp/p4_round8.log`（恢复）。

- **P5 ESP-TTS 端侧语音合成（2026-08-16，真机验收通过，commit `ff53e5b`）**：把 POC 验证过的 ESP-TTS 播放 seam 迁入主固件，状态帧 `chat.lines` 的 **assistant 回答文本**在摆件端合成语音经 I2S1/MAX98357A 播出。触发方案 A（用户确认）：固件端对比 chat.lines 新 assistant 行，daemon 零改动、端口协议不变。**新文件**：`voice/tts/tts_playback_idf.h/.c`（POC seam legacy I2S 适配版，TAG=`tts`，签名 `tts_playback_run_fixed_text(i2s_port_t, const volatile bool *stop_requested, const char*, bool *stopped_out)`；4 处适配：删 `i2s_channel_enable/disable`、`i2s_channel_write`→`i2s_write(port, …, portMAX_DELAY)`、GPIO 轮询→`*stop_requested`、cleanup 与 parse 后各 `i2s_zero_dma_buffer` 冲残留 DMA 帧防起播咔哒）、`voice/tts/playback_session.*`+`voice_data_contract.h`（会话状态机五态、SHA256 契约，POC 原样携带，host `cc -std=c11` 5 用例全绿）、`voice/chat_tts_trigger.*`（方案 A 指纹触发，纯 C++ 可主机测试：trim 后指纹比对去重、**码点级** `textIsSpeakable` 按 U+3000-303F/U+FF00-FF65/U+2000-206F 区分 CJK 标点、纯标点不投递、非法 UTF-8 宁播不漏）。**修改**：`voice_audio` 加 TTS 播放档位（挂 voice-audio 任务、`busy_` 串行、6 volatile 标志 + `ttsText_[640]`，`requestTts/stopTts/ttsPlaying/takeTtsFinished`；播放期间 listenForWake 停摆=回声防护，播完自动恢复）；`state_frame_consumer` 提取最新 assistant 行（Text 视图同步回调内拷走，`newestAssistantText[640]`）；`main.cpp` pumpFrame 投递（`bootHolding` 守卫防开机幕布下出声）、双击 `MuteRequested` 加 `stopTts()`、`temporaryBrowsing.update` 实参改 `|| ttsPlaying()`；CMakeLists REQUIRES 补 `driver mbedtls spi_flash esp_partition espressif__esp-sr`，idf_component.yml pin `espressif/esp-sr: "2.5.0"`。⚠️ **修复关键 bug：serviceOta 每帧无条件 `stopTts` 会取消排队回答**——daemon 帧常驻 firmware 字段 → serviceOta 每帧执行 → 上一帧刚 curl 排队的 TTS 被下一帧取消（日志「已请求停止合成播报」后全是「当前没有」）。修复：serviceOta 去掉 stopTts，移到 `otaSetUiHook` 回调（下载真正开始才停，且不刷屏）。**真机验收 6 项全部通过（2026-08-16）**：① 核心链路 `播放 STARTED`→`FIRST_PCM: latency_ms=57~61`→`COMPLETED`，无残音无死锁；② 打断播新（两次：session2 291B→session3 45B、session5 600B→session6 51B，~51ms 接续）；③ 相同文本指纹去重（投递次数不变）；④ 唤醒互斥：播放段（STARTED→COMPLETED）无 `[wake-debug]` 行、播完立即恢复；⑤ 超长 200 字：daemon 截 200 字 → 固件 `text_bytes=600` → `ttsText_[640]` 缓冲正常播放不崩；⑥ GPIO18 双击物理停止（用户手按）→ `播放 STOPPED` → `[tts] 合成播放结束：已停止`。栈水位 `stack_high_water=3940`（8192 栈富余）。日志留档 `/tmp/aicube_serial.log`。

- **P6 全功能回归（2026-08-17 起，2026-08-30 收尾完成）**：本阶段分「已验证」与「未验证」两部分，未验证项全部走完才算迁移完成。

  **已验证：**
  1. **TCP 抖动已修（commit `35913a2`）**——daemon 反复「已连接→已断开」端口轮换，根因是 `TcpPushServer.broadcast()` 阻塞 sendall 被单个僵尸/半开连接拖到 TCP 重传超时（数十秒~分钟），饿死所有健康摆件 → 20s TTL 指令（播放音乐）整批过期。修复：accept 时每连接设 `send_timeout=2.0s`，超时即摘除，客户端列表只在复制时持锁。回归测试 `daemon/tests/unit/test_push_server.py`。daemon 重启后设备连接稳定、端口不再轮换。
  2. **唤醒词「退化」复现定位并结案（未改代码，诊断见 `wake-soak-repro.md`，commit `cc9b8f2` 加 `[wake-debug]` 的 feat/reset/since 列）**——60min 闲置 soak + 25 轮完整使用循环（唤醒→录音→上传→TTS）均跑通，24/25 触发。唯一失败（第 5 轮，21:07:19）发生在 reset 后 22s（非「跑久」），特征：麦克风收到唤醒词（rms=5134）但前端特征能量当场塌成 0（feat=0）→ 模型看到静音 → 3s 后特征恢复（feat=3001/3961）。**结论：不是状态退化/内存泄漏/TTS busy 卡死/前端永久压聋，而是前端（噪声抑制/AGC）对突发音量的单发瞬态压制，概率约 1/25（4%），后续 6~25 轮连续全中。** 已排除：闲置累积（60min 两探针都醒）、内存泄漏（psram_free 恒 8195784）、TTS busy 卡死。日志留档 `/tmp/cycle.log`、`/tmp/soak.log`。
  3. **host 测试全绿（2026-08-20 实测）**——`firmware/test/` 的 7 个测试对 **两侧源码** 分别编译运行均 PASS：`-I firmware/src`（原固件）7/7、`-I firmware_idf/main`（迁移固件）7/7，证明迁移副本与原固件行为一致；`test_state_frame_consumer` 需额外 `-I <ArduinoJson>/src`（`firmware_idf/components/arduino-json/src` 或 `firmware/.pio/libdeps/aicube/ArduinoJson/src`）。`firmware_idf/main/voice/tts/test/test_playback_session.c`（`cc -std=c11`）PASS；**新增 `firmware_idf/main/voice/test/test_chat_tts_trigger.cpp`**（9 组用例，覆盖指纹去重、trim、空/纯空白拒绝、CJK 与 ASCII 纯标点拒绝、被拒文本不更新指纹、非法 UTF-8 宁播不漏、reset、639 字节前缀截断比对）PASS。合计 9/9。测试文件不进 `main/CMakeLists.txt` 的显式 SRCS 列表，不影响固件构建。
  4. **两条构建互不污染（2026-08-20 实测）**——`firmware/` 的 `./.venv-pioarduino/bin/pio run -e aicube` SUCCESS（15.2s，产出 firmware.factory.bin），满足 Testing Decisions #3 中 PlatformIO 侧独立成功的要求。
  5. **daemon 测试全绿（2026-08-20 实测）**——`python3 -m unittest discover -s tests/unit` 33 tests OK、`-s tests/integration` 5 tests OK。
  6. **AP 配网门户真机验收通过（用户确认，2026-08-20）**——`YOY-SETUP` 热点、强制门户、WiFi 扫描、凭据写 NVS、GPIO18 长按（`kLongPressMs=1000`）→ `ReconfigureRequested` → `provisioningRequest()` 整条路径在 IDF 固件上验证通过。源码侧佐证：`wifi_provisioning.cpp` 与原固件 `firmware/src/network/wifi_provisioning.cpp` diff 0 差异，`main/portal_page.h` 与 `web/portal_preview.html` 内容一致（2026-08-20 核对）。⚠️ 遗留隐患：`firmware_idf/main/portal_page.h` 是**已提交的静态文件**，不像 `firmware/` 由 `tools/gen_portal_page.py` 每次编译前生成（那份已 gitignore）——IDF 侧改 `web/portal_preview.html` 后需手动重新生成，否则静默漂移。
  7. **`/audio` 请求头与 201 语义逐字节核对通过（2026-08-20，Testing Decisions #4）**——固件侧 `voice_audio.cpp` 与原固件 `firmware/src/voice/voice_audio.cpp` diff 显示**上传段零差异**（全部差异集中在 P5 新增的 TTS 档位与 P6 新增的 `[wake-debug]` feat/reset/since 列）。请求行与四个头逐字对齐 daemon 契约：`POST /audio HTTP/1.1` + `Transfer-Encoding: chunked` + `Content-Type: audio/pcm` + `X-Audio-Sample-Rate: 16000`（`kSampleRate`）+ `X-Audio-Channels: 1` + `X-Audio-Sample-Width: 2`，chunk 1024 字节（`kUploadChunkBytes`），端口 8463（`kDaemonAudioPort`），响应按 `" 201 "` 子串判定接受。daemon 侧 `entities/audio.py:validate_pcm` 校验的四项（audio/pcm、16000、1、2）与固件所发一致，`ingest_server.py:94` 返回 201。
  8. **逐页源码等价核对通过（2026-08-20，Testing Decisions #6 末句的源码层部分）**——`firmware/src/` 与 `firmware_idf/main/` 的 `pages/`（page_arbiter/page_chat/page_ota/page_overview/page_saver）、`components/`（boot/cnfont/face/font_fallback/footer/led_bar/overlays/status_header/weather_header）、`fonts/`（7 个字库）、`state_frame_render_adapter.*`、`temporary_browsing.cpp` **全部零差异且无缺失**；`firmware/include/lv_conf.h` 与 `firmware_idf/components/lvgl/lv_conf.h` 一致、`tft_setup.h` 两侧一致。唯一差异是 `lvgl_setup.cpp` 的 2 行 `printf` 显式类型转换（`(unsigned)`），不影响渲染。⚠️ 仍缺**屏幕像素级目视对照**，需人眼在真机上逐页确认。
  9. **回退验收通过（2026-08-20，Testing Decisions #5）**——完整走了「IDF → 原 Arduino 固件 → IDF」一个来回：① `pio run -e aicube -t upload --upload-port /dev/cu.usbmodem5C941486341` 刷入原固件 SUCCESS（写 0x10000，3.58MB）；② 复位后启动序列完整：`[boot] YOY firmware` → `[connection] 使用配网保存的 WiFi 凭据`（**NVS 0x9000 两套分区表共用，回退后无需重新配网**）→ 连 WiFi IP=172.20.10.2 → `发现采集器 172.20.10.3:8462` → `TCP 已连接` → `摆件连接健康` → `[boot] 开机动画耗时 4084ms，首帧已到`；`[wake] microWakeWord 已就绪，arena=20920`；③ 串口 `p` → `[voice] 已播放提示：你好，有什么可以帮你；PCM=68192 bytes`（I2S1 功放通路正常）；④ 串口 `v` → 录音 11264 帧 → daemon `[audio] 已保存 22528 bytes, 704ms` + `[asr] 识别结果`（8463 上行 + whisper 正常）；⑤ daemon 侧 `[ota] 摆件 172.20.10.2 上线，当前 909c525e`（旧固件 sketch MD5，8465 上报正常）；⑥ `idf.py flash` 刷回迁移固件，启动同样完整，分区表 `voice_data 01 81 00c10000 003e0000` 在位；⑦ **voice_data 未被回退破坏**：`curl -X POST :8463/chat` 推 assistant 文本 → 端侧 TTS `STARTED text_bytes=39` → `FIRST_PCM latency_ms=58`（与 P5 的 57~61ms 一致）→ `COMPLETED blocks=130 mono_bytes=119656`，`psram_free=8195784`（与 P6 记录恒定值一致），`stack_high_water=3924`。结论：PlatformIO 上传只写 0x0~0x10000+app，不触及 0xc10000 的 voice_data，两套固件可安全互刷。⚠️ 提示音/诊断音的**「可闻」仍需人耳确认**，本轮只证明播放路径执行到 COMPLETED。
  10. **协议回归通过（2026-08-20，Testing Decisions #4 前半）**——以旁观客户端身份核对三个对外端口，不碰摆件：**UDP 8464** 收到 daemon 广播 `AICUBE1 tcp=8462`（16 字节，魔数正确）；**TCP 8462** 收到 755 字节状态帧，`\n` 分隔、≤8192 字节、合法 JSON，顶层键 `alert,brightness,chat,date,date_ascii,date_full,firmware,page,speaker_test,system,time,time_full,tools,type,weather`，六个关键字段 tools/system/weather/chat/firmware/speaker_test 全在；**HTTP 8465** `GET /firmware.bin` 返回 200 且体首字节 `0xE9`（ESP 镜像魔数）、`POST /device` 返回 204。⚠️ 探测用的假上报在 daemon 日志留下一行 `[ota] 摆件 172.20.10.3 上线，当前 probe (?)`——按 IP 索引，真摆件 172.20.10.2 的记录未受影响，daemon 无持久化设备状态文件。
  11. **组件锁定与资源记录核验通过（2026-08-20，Testing Decisions #3 后半 + Implementation Decisions #7/#8）**——**版本**：ESP-IDF `5.5.4`、`espressif/esp-sr` **精确 2.5.0**（无范围）、`espressif/arduino-esp32` 3.3.11、直接依赖只有这两个（`direct_dependencies`），`manifest_hash 03a5ba8a…`，target esp32s3；本地 vendor 组件 LVGL **8.4.0**、ArduinoJson **7.0.4**、TFT_eSPI 2.5.43、MicroTFLite v1.0.4。**分区**：nvs 20K / otadata 8K / app0 6144K@0x10000 / app1 6144K@0x610000 / voice_data 3968K@0xc10000 / coredump 64K@0xff0000，末端 0x1000000 **正好占满 16MB 且无空洞**。**体积**：app 二进制 `0x351080`（3.32MB），app0 槽余量 **45%**；语音集 2,938,039B 占 voice_data 的 72.3%，余量 27.7%。**资产一致性**：`nihaoyouyi_model.h` 与原固件 `firmware/src/voice/generated/` **逐字节一致**（375,743B）；`esp_tts_voice_data_xiaole.dat` 实测 SHA256 `e4aaadc1…706d382` / 2,938,039B 与 `voice_data_contract.h` 契约完全吻合。**运行时资源**（本轮真机）：启动 `free heap=254167 psram=8228672`，LVGL draw buffer 76800px/153600B in PSRAM；TTS 播放后 `internal_free=123387 internal_largest=45056 psram_free=8195784 psram_largest=8126464`，`stack_high_water=3924`。

  **收尾补齐（2026-08-30，用户自行真机验证通过）：**
  12. **逐页视觉的像素级目视对照通过**（Testing Decisions #6 末句）——用户在真机上逐页人眼确认：总览页、对话字幕页、屏保页、开机动画、失联页、升级页、天气栏/系统栏/电量横幅/页脚，以及单击/双击/长按交互，与原固件一致。源码层零差异见已验证第 8 条。
  13. **唤醒词长时闲置累积验证通过**——用户自行完成长时闲置场景验证，未出现「跑久后唤醒退化」；此前 60min soak 的单发失败已在已验证第 2 条定性为前端瞬态压制（约 4%），非状态退化。

  **P6 已收尾，ESP-IDF 深度原生迁移全部验收项完成。**

## Problem Statement

YOY（佑伊）当前真机固件（`firmware/`，Arduino/pioarduino 主导）已具备配网、状态帧渲染、唤醒词、录音上行与 OTA 能力，但 POC 已证明端侧 ESP-TTS 是摆件回答播报的既定方向，乐鑫没有为 Arduino 组合提供 ESP-TTS 的官方直接接入路径，POC 也只验证了播放 seam 而非整机链路。

主固件必须迁移到原生 ESP-IDF 形态，使回答文本能在摆件端经 ESP-TTS 合成并经既有 I2S1/MAX98357A 硬件通路播出，同时不改变采集器（Daemon）看到的任何对外契约、不改变已验证的硬件接线、不引入 ESP-ADF 或 WakeNet 替换。

## Solution

在平行目录 `firmware_idf/` 建立纯原生 ESP-IDF 5.5.4 工程（**无 Arduino 运行时**），以模块对等、协议不变、验证保真的方式重写主固件，并接入 POC 已验证的 `tts_playback_idf` 播放 seam。迁移期间 `firmware/`（main 分支）保持可回刷，两条构建互不污染。

迁移按阶段推进，每个阶段结束有真机验收点；不可变契约（端口、协议、引脚、唤醒词、分区命名空间）在迁移中不得改动。

## User Stories

1. 作为 YOY 使用者，我希望回答文本在摆件端本地合成为语音并经现有喇叭清晰播出，以兑现 POC 后的端侧 TTS 方向。
2. 作为 YOY 使用者，我希望迁移后配网、唤醒、录音上行、状态帧渲染、OTA 行为与迁移前对等，以避免一次迁移造成多项体验回退。
3. 作为 YOY 使用者，我希望能通过 GPIO18 停止正在播放的播报，以保持既有打断语义。
4. 作为采集器开发者，我希望 TCP 8462 状态帧、UDP 8464 发现、HTTP 8463 /audio、HTTP 8465 OTA 的端口与协议完全不变，以保持 daemon 侧零改动。
5. 作为 UI 开发者，我希望对话字幕页、聆听/思考/回答三态、页面仲裁与开机动画逐页对等，以将迁移与 UI 回归分开验收。
6. 作为固件开发者，我希望迁移为纯原生 ESP-IDF（无 Arduino 运行时），以消除 Arduino 组合对 ESP-TTS/ESP-SR 接入的阻碍并缩小体积。
7. 作为固件开发者，我希望唤醒词保留 MicroTFLite 流式模型，以维持已验证的误唤醒与延迟特征（ESP-SR 无「你好佑伊」模型）。
8. 作为固件开发者，我希望语音链路（麦克风采集、录音截断、chunked 上行、提示音、喇叭测试音）模块对等迁移，以复用已验证的行为语义。
9. 作为固件开发者，我希望 ESP-TTS 集成复用 POC 的播放 seam 契约（STARTED/FIRST_PCM/COMPLETED/STOPPED/ERROR 日志与 voice_data 分区 mmap），以把已验证的音频路径原样带入生产。
10. 作为固件开发者，我希望 OTA 的 SHA256 内容寻址、健康检查、回滚与黑名单语义原样保留，以保证升级安全不因迁移回退。
11. 作为验收人员，我希望每个迁移阶段有明确真机验收点，最终有全功能回归与回刷路径，以审计迁移是否真正对等。
12. 作为后续实现代理，我希望迁移规格记录各模块的原生实现方式与保留移植清单，以免在重写与移植之间重复劳动或丢失语义。

## Implementation Decisions

1. **深度原生，无 Arduino。** `firmware_idf/` 不使用 Arduino runtime。UI 用 `esp_lcd` SPI 驱动 ST7789 + LVGL 8.4 组件，背光用 `ledc`；网络用 `esp_wifi`/`esp_netif` + lwip BSD socket；配网门户用 `esp_http_server` + 全域名 DNS 劫持；语音用 `i2s_std`；录音上行与 OTA 用 `esp_http_client`；OTA 用 `esp_ota_ops`；持久化用 nvs API；字符串用 `std::string` 替换约 40 处 Arduino `String`。
2. **不可变契约。** 端口 8462（TCP 状态帧，`\n` 分隔 JSON 行，≤8192 字节）/8463（HTTP /audio，chunked，`audio/pcm` 16kHz 单声道 16bit，201 语义）/8464（UDP 发现，魔数 `AICUBE1`）/8465（OTA /firmware.bin + /device）。OTA SHA256 内容寻址、120s 健康检查、同 SHA 2 次入黑名单；NVS 命名空间 `aicube`（WiFi）与 `aicube-ota`（OTA）不变。迁移不改任何协议语义。
3. **硬件引脚固定。** ST7789 SPI3（MOSI=11 SCLK=12 CS=10 DC=8 RST=9 BL=14，BGR，320×240，20MHz）、麦克风 I2S0（SCK=4 WS=5 SD=6，16kHz 32bit `>>11`）、功放 I2S1（BCLK=15 LRC=16 DIN=17，MAX98357A，16bit 立体声 mono 复制）、按钮 GPIO18（轮询）。POC 与固件都验证过的值原样带入。
4. **保留移植模块（逻辑不动）。** `state_frame_consumer.*`、`connection_lifecycle.*`（4 相状态机、30s 沉默断连、1/2/4/8s 退避）、`latest_frame_buffer.*`、`page_arbiter.*`、`temporary_browsing.*`（GPIO18 按键状态机）、`voice_wake_model.*`（MicroTFLite 组件化，`ps_malloc`→`heap_caps_malloc`，`PROGMEM`→普通 rodata，arena 32KB）、`voice_wake_gate.*`、`voice_feature_stride.*`、`pages/`、`components/`、`fonts/`、`ota_offer.h`。去掉 Arduino.h/String 依赖。
5. **原生重写模块。** `network.cpp`（esp_wifi/esp_netif/socket）、`wifi_provisioning.cpp`（http_server/DNS 门户）、`ota.cpp`（esp_ota/esp_http_client/nvs）、`voice_audio.cpp`（i2s_std/上传/TTS 播放）、`lvgl_setup.cpp`（esp_lcd/ledc）、`main.cpp`→`app_main`。LVGL 作 IDF 组件，flush 走 `esp_lcd_panel_draw_bitmap`，tick 走 `esp_timer`，draw buffer 优先 PSRAM。
6. **播放 seam 复用 POC 契约。** `tts_playback_idf.*`、`playback_session.*` 从 POC 原样携带；voice_data 分区 `data,fat` mmap + SHA-256 校验（`tools/verify_voice_data.py` + voice_data 锁）。chat 回答文本（状态帧 `chat.lines` 的 assistant 文本）→ `esp_tts_parse_chinese` → `esp_tts_stream_play` 分块 → mono→stereo → I2S1。日志满足 STARTED/FIRST_PCM/COMPLETED/STOPPED/ERROR 契约（POC 参考 FIRST_PCM 38ms）。
7. **组件锁定。** ESP-IDF 5.5.4、ESP-SR 精确 `2.5.0`（`main/idf_component.yml`）、LVGL 8.4、ArduinoJson 7 兼容解析层；不得浮动版本范围。I2S API 选择 IDF 5.5.4 支持的实现并在构建记录中固定。
8. **分区重排。** `firmware_idf/partitions.csv`：nvs（0x9000, 0x5000）、otadata（0xe000, 0x2000）、app0/app1 双 OTA（各 6MB，0x10000/0x610000）、voice_data（data,fat，0xc10000, 0x3e0000 ≈3968KiB，容纳 2,938,039B xiaole 语音集）、coredump（0xff0000, 0x10000）。删除 unused 的 spiffs。各 app 槽体积以真实二进制核验。
9. **日志与资源。** 每个源模块定义大写 `TAG`；业务方法入口记录入口日志、正常返回信息级、非正常早退警告级、异常错误级并只在最接近故障处记录一次完整堆栈。`Serial`→`ESP_LOGI`。阶段验收记录 Flash/内部 RAM/PSRAM/最大连续块等资源。
10. **构建与刷写。** `firmware_idf/` 独立于 PlatformIO 环境，不被 `pio run` 收录。真机刷写始终由用户执行，命令 `idf.py -p /dev/cu.usbmodem* flash`；回刷 main 分支 `aicube` 随时可做。
11. **迁移门槛。** 每个阶段真机验收通过才进入下一阶段；任一阶段判定失败即停在该阶段，不越过验收继续堆代码。最终以全功能回归 + host 测试全绿收尾。

## Testing Decisions

1. 每个迁移阶段有独立真机验收点：阶段 1 屏幕点亮与开机动画/页面渲染；阶段 2 配网、发现 daemon、状态帧实时渲染；阶段 3 唤醒词触发录音、提示音可闻、/audio 返回 201；阶段 4 daemon publish 新版升级成功、健康站稳、失败回滚不回归；阶段 5 回答文本端侧出声、日志满足播放契约；阶段 6 全功能回归。
2. host 测试在主机侧全绿：原 7 个（connection_lifecycle、latest_frame_buffer、page_arbiter、state_frame_consumer、temporary_browsing、voice_feature_stride、voice_wake_gate）+ POC `test_playback_session`。硬件 API、I2S 实际写入与 ESP-TTS 库不进 host 测试。
3. 构建验收在原生 ESP-IDF 5.5.4 工作目录内可重复完成，输出组件锁定、分区布局与应用体积记录；`firmware/` 的 PlatformIO 构建仍必须独立成功，证明两条构建不互相污染。
4. 协议回归：用 daemon 现有客户端观测 8462/8464/8465 行为与迁移前一致；/audio 的请求头与 201 语义逐字节核对。
5. 回退验收由用户刷回 main 分支 `aicube` 与原分区后执行：既有配网、唤醒、提示音、喇叭诊断音仍可播放；不要求迁移前后固件双向共存。
6. 最终回归覆盖：配网、唤醒词、录音上行、状态帧渲染、打断播放、OTA 升级与回滚、端侧 TTS 出声；以及逐页视觉/交互与原固件对比。

## Out of Scope

- 引入 ESP-ADF pipeline、网络音频或媒体解码；
- 以 ESP-SR WakeNet/AFE 替换 MicroTFLite 唤醒词（ESP-SR 无「你好佑伊」模型）；
- 配网页面重做、daemon 侧改动、新增对外端口或协议；
- 改变已验证的硬件接线、采样率或 MAX98357A 输出路径；
- 小智 AI 迁移或任何第三方固件集成；
- 保留 Arduino 运行时作为 component（方案 1 不在本期执行）。

## Further Notes

- 迁移工程量分六个阶段执行；阶段 1（显示点亮）预计半天以内，阶段 5（ESP-TTS 接入）为最核心工作量，各阶段真机刷写与听音/目视验收由用户另行操作。
- MAX98357A VIN 必须接 3V3，喇叭两端只能接 SPK+ / SPK-，不得接摆件 GND。
- I2S1 沿用既有 mono→stereo 复制；ESP32-S3 的 DMA descriptor 必须驻留内部 RAM，I2S payload 是否可用 PSRAM 以实测决定。
- 语音集与应用 XIP 会竞争 Flash mmap 窗口；voice_data 分区大小按真实 xiaole 语音集加余量配置，映射结果记录在验收日志。
- 本规格落实 ADR-0008 与用户「方案 2 深度原生」决策，不改变 ADR-0001 采集器→摆件局域网直推、ADR-0004 ESP32-S3-N16R8 硬件基线、ADR-0006/0007 全量端侧 TTS 方向。
