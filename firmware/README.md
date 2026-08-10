# 真机固件（LVGL 保留模式）

基于 LVGL v8.4 的 ESP32-S3 固件，通过 UDP 自动发现局域网内的 daemon 并接收 TCP
JSON 状态帧，渲染三页面 + 全局天气/系统状态栏/叠加层 + 开机动画。

## 目录结构

| 目录 | 作用 |
|------|------|
| `src/` | 主固件源码：`main.cpp` 接线 + `pages/`（页面）、`components/`（UI 组件）、`network/`（连接管线）、`voice/`（唤醒与录音）、`fonts/`（字库），详见下文「架构」 |
| `include/` | 库级配置头文件：`tft_setup.h`（TFT_eSPI 屏幕/引脚定义）、`lv_conf.h`（LVGL 配置），由 `platformio.ini` 的 build_flags 强制包含 |
| `hwtest/` | 硬件通路最小测试工程（`tone`/`mic`/`tflite`），各自对应 `platformio.ini` 里独立的测试 env，不碰主固件，详见下文「硬件通路测试环境」 |
| `test/` | 主机端单元测试：纯 C++（`main()` + `assert`，不依赖 Arduino），本地编译运行，覆盖步幅、门控、页面仲裁等可移植逻辑 |
| `tools/` | 构建期脚本：`gen_portal_page.py` 与 `fetch_wake_model.py` 由 `platformio.ini` 的 `extra_scripts` 自动执行；`embed_mp3.py` 手动把 MP3 转成 `hwtest/tone/song_data.h` |

## 架构

- **多模块应用**：`src/` 按职责分三个子目录（页面 / 组件 / 网络），共享的
  胶水与域类型留在根目录。`main.cpp` 只做 `setup()` 和 `loop()` 接线与节拍。
- **模块清单**：

  ```
  src/
    main.cpp              — setup() + loop()，仅含板级初始化与循环节拍
    colors.h              — 全部 RGB565 调色板常量 + C565/lv565/brandColor
    lvgl_setup.h/.cpp     — LVGL 驱动（lvFlush/lvglInit）+ 背光 PWM + 页面路由（
                            buildUi/applyFrame/showPage/waitingUpdate）
    router.h              — 页面路由接口声明
    state_frame_consumer.* — 状态帧解析/校验/路由（网络 → 渲染的管线中枢）
    state_frame_render_adapter.* — 状态帧 → LVGL 各页面更新的适配器
    state_frame_types.h   — 状态帧域类型（页面/覆盖层共享）
    temporary_browsing.*  — 按键时序、临时页面、超时与打断的最终页面选择
    ota.h/.cpp            — OTA 在线升级客户端（下载/校验/回滚/黑名单，ADR-0005）
    ota_offer.h           — 待升级固件的描述（状态帧解析端与下载端共用的值类型，
                            不依赖 Arduino.h，故可进主机端测试）
    text_view_string.h    — 帧文本视图工具
    portal_page.h         — 配网页 HTML（编译期由 tools/gen_portal_page.py 生成，勿手改）
    pages/
      page_overview.h/.cpp — 总览页田字格
      page_saver.h/.cpp    — 屏保页（星星呼吸 + 睡眠机器人）
      page_chat.h/.cpp     — 对话字幕页（佑伊三态 + 滚动字幕）
      page_ota.h/.cpp      — 升级页（进度条 + 「别拔电」/ 失败态，全屏接管）
      page_arbiter.h/.cpp  — 页面仲裁：升级页 > 等待页 > 浏览页的优先级（纯函数）
      page_id.h            — 页面标识（临时浏览与 LVGL adapter 共用）
    components/
      face.h/.cpp          — YOY 字母脸组件（faceCreate/faceUpdate，像素字体 + lv_anim）
      led_bar.h/.cpp       — LED 分段条组件（ledBarCreate/ledBarUpdate）
      overlays.h/.cpp      — 电量横幅覆盖层（夜间只降背光，不画角标）
      status_header.h/.cpp — 全局右上角网速/CPU/内存状态栏（不含电量）
      weather_header.h/.cpp — 全局左上角地区/天气/温度状态栏
      footer.h/.cpp        — 页脚（总览/对话两页共用的日期时间条）
      boot.h/.cpp          — 开机动画（本地播放，不依赖 daemon）
      cnfont.h/.cpp        — 中文字库验收演示
      font_fallback.h/.cpp — 中文字库缺字回退
    network/
      network.h/.cpp       — 非阻塞摆件连接（后台 WiFi / UDP / TCP adapter）
      connection_lifecycle.* — 连接状态、沉默超时与 1/2/4/8 秒退避策略
      latest_frame_buffer.* — 跨任务只保留最新完整状态帧
      wifi_provisioning.*  — AP 配网（E1）：热点 + 强制门户 + NVS 凭据
  ```

  跨目录引用写完整路径（如 `#include "components/face.h"`），同目录内与
  根目录头文件用裸文件名（`src/` 在编译 include 路径上）。

- **UI 框架**：LVGL v8（Flex/Grid 布局），所有页面在 `buildUi()` 中一次性创建，
  运行时只更新控件属性，不创建/销毁控件
- **页面路由**：`showPage()` 切换当前可见页面，隐藏其余；daemon 断连 30 秒自动切
  到等待页。「该显示哪一页」由 `pages/page_arbiter.h` 单独裁决（升级页 > 等待页 >
  临时浏览/自动展示决出的页），`loop()` 每轮只切一次页
- **连接管线**：后台 FreeRTOS 任务负责 WiFi → UDP 发现 → TCP 收帧，只向主循环
  交付最新的完整状态帧；30 秒没有有效帧会主动断开沉默 TCP 并重新发现；
- **渲染管线**：主循环反序列化 JSON 并反馈连接健康 → `applyFrame()` 路由到
  页面更新函数 → `lv_timer_handler()` 驱动 LVGL 刷新；网络任务不接触 LVGL
- **局部刷新**：draw buffer 为 320×40 行（12.5% 屏），单缓冲

### 页面清单

| 页面 | 模块 | 说明 |
|------|------|------|
| 总览页 | `page_overview` | 田字格工具状态：表情脸 + 工具名 + 模型名 + LED 上下文条 + 多会话角标 |
| 对话页 | `page_chat` | 语音对话字幕 + 佑伊三态表情 |
| 屏保页 | `page_saver` | 夜间星星闪烁 + 睡眠机器人 + 小字时间 |
| 等待页 | `lvgl_setup`（内联） | daemon 断连/未就绪时的回退画面 |
| 升级页 | `page_ota` | OTA 下载进度 + 「别拔电」；失败态交代原因后自动放行 |

### 组件

- **LED 分段条**：`led_bar` 模块，Flex 行，≥80% 变红 + 辉光
- **表情脸**：`face` 模块，Press Start 2P 像素字体写的「YOY 字母脸」，字母帧由内部
  550ms 定时器自走（不跟 daemon 推送节拍）；四种情绪各配一组 `lv_anim`——
  工作 YOY/YoY 呼吸 + 轻摆、睡眠 yoy 打盹 + 右上角飘 z（多张脸错开 300ms）、
  冒汗 Y0Y 抖动 + 汗珠滴落、报错 YxY 硬切闪烁；对话页另有聆听/思考（摇头 +
  转问号）/回答三态。动画参数逐条对应 `web/cube_preview.html` 的 @keyframes
- **电量横幅**：`overlays` 模块，红色闪烁（≤20%）/绿色常亮（100%），压在所有页面之上
- **系统状态栏**：`status_header` 模块，在右上角一行显示下载/上传网速，文字纯白、字体字号跟页脚一致；失联或无数据时隐藏。电量不在这里显示，交给电量横幅
- **天气状态栏**：`weather_header` 模块，在左上角显示地区、天气和温度；过宽时隐藏天气描述，失联或数据不完整时隐藏
- **页脚**：`footer` 模块，总览 / 对话两页共用一枚——`2026-07-21 周二 ·
  00:41:23`，深色圆角底衬 + 带中文回退的小字（周几是中文）。数据取状态帧的
  `date_full` / `time_full`，与屏保页用的 `time` / 开机彩蛋用的 `date_ascii` 是分开的两套
- **开机动画**：`boot` 模块，本地播放不依赖 daemon——纯 YOY 字标（淡入 →
  缩放 .6→1 → 定格 → 淡出）。总时长不固定：缩放跑完就定格，一直定到 daemon
  首帧到达（下界 2600ms，封顶 15s 后淡出到等待页；需要配网则立刻收尾）。
  `playBoot` 的定格靠调用方注入的 `BootHoldFn` 回调决定何时收尾，boot 模块
  自己不认识网络。节日日期把字标连辉光换成节日色，日期取 NVS 里上次所见，
  当天首帧状态帧到达后若是彩蛋日再补播一次（补播固定 3 秒，不定格）

### 配色

品牌色：Claude 橙、Codex 绿、Gemini 蓝、Grok 灰，全部通过 `C565()` 宏转换为
RGB565。语义色：DANGER 红、GOOD 绿、AMBER 琥珀、CHATC 青。全部定义在 `colors.h`。

### 编译

```bash
cd firmware
./.venv-pioarduino/bin/pio run
# 成功标志：RAM 14.5% / Flash 28.8%（不含任何演示宏的默认配置）
```

### 验收演示

每个页面/组件模块都内置 `*_DEMO` 编译宏。把对应模块的 `#ifndef *_DEMO` 定义
置为 `#define *_DEMO 1`，重刷即可在真机屏看到该组件的独立验收效果（屏幕事件
归该演示所有，不跑常规页面路由）。当前演示清单：

| 宏 | 效果 |
|----|------|
| `LEDBAR_DEMO` | 一条 6 段、点亮 4 段、hot 变红的 LED 条 |
| `FACE_DEMO` | 四态脸一排：work / sleep / sweat / error |
| `OVERVIEW_DEMO` | 3 工具 2×2 田字格（含空格斜纹） |
| `SAVER_DEMO` | 屏保页 |
| `CHAT_DEMO` | 对话字幕页（你/智中文字幕 + 闪烁光标） |
| `CNFONT_DEMO` | 两档中文字库全段验收 |
| `OVERLAYS_DEMO` | 红色标题栏闪烁 + 降背光 |

## 硬件通路测试环境（hwtest/）

独立于主固件的最小测试环境（各自只编 `hwtest/<名>/`，不碰屏幕/LVGL/配网），
逐个验证硬件通路，语音 V1' 正在用：

| 环境 | 目录 | 验证内容 |
|---|---|---|
| `tonetest` | `hwtest/tone/` | I2S1 → MAX98357A → 喇叭出声（2026-07-30 已通过） |
| `mictest` | `hwtest/mic/` | MS4030 → I2S0 录音（串口音量条）+ 录 3 秒到 PSRAM 经功放回放 |
| `tflitetest` | `hwtest/tflite/` | MicroTFLite 在本 Arduino 工程编译链接 + streaming 算子注册冒烟 |

```bash
./.venv-pioarduino/bin/pio run -e mictest -t upload
./.venv-pioarduino/bin/pio device monitor -e mictest
```

主固件现已持续监听 MS4030：16kHz PCM 经 microfrontend 和“你好佑伊”模型做端侧
唤醒推理；命中后主循环切入 `PG_CHAT`，显示“你好，有什么可以帮你？”占位字幕，
I2S1 播放同句提示音，再自动录音（静音 700ms 自动收尾、满 8 秒强制截断），
经 chunked HTTP POST 到 daemon 的 `:8463/audio`，
daemon 返回 201 后在 `daemon/var/audio/` 留下 WAV。串口输入 `v` 仍可跳过模型直接录音，
用于硬件验收和调试；串口输入 `p` 可单独播放唤醒提示音，`w` 可强制跑一遍完整唤醒链路；
监听期间每秒输出一次音量和模型置信度诊断；正式中文模型替换只改构建期模型资产与元数据。
模型输入为 `1×3×40`，必须连续填满 3 帧后再推理一次，不能每帧移动重叠窗口；该步幅逻辑
已有本地回归测试。2026-08-09 真人说“你好佑依”实测概率达到 250/255，并成功完成
提示音、8 秒录音、256000 bytes 上传和 HTTP 201 响应。
提示音资源 `voice_prompt_data.h` 必须只包含 WAV 的 `data` 区块 PCM，不能按固定 44 字节跳过 WAV 头，
因为 macOS 生成的 WAV 可能包含额外元数据区块。

## 刷机步骤（硬件到货后）

1. **引脚已确认**（2026-07-15，按实物丝印照片核对，见 docs/硬件/硬件方案.md
   「GPIO 引脚分配」）：`include/tft_setup.h` 里的值就是最终值，无需再改；
2. **接线**（面包板杜邦线；全部模块已于 2026-07-30 接入，完整引脚表以
   docs/硬件/硬件方案.md「GPIO 引脚分配」为准，此处只留屏幕部分备查）：

   | 屏引脚 | 接到 | GPIO |
   |---|---|---|
   | VCC | 3V3 | - |
   | GND | GND | - |
   | SCL | TFT_SCLK | 12 |
   | SDA | TFT_MOSI | 11 |
   | RES | TFT_RST | 9 |
   | DC | TFT_DC | 8 |
   | CS | TFT_CS | 10 |
   | BLK | TFT_BL | 14 |

3. **配 WiFi**：无需改代码。首次开机（或长按按钮）进入配网模式，手机连
   热点 `YOY-SETUP`，在自动弹出的配网页里选 WiFi 输密码即可（E1，
   凭据存 NVS，换网重复此流程）；
4. **USB 连板刷入**：开发板有两个 Type-C 口，丝印标 `USB`/`COM` 的那个
   （经原生 USB CDC 转串口）用来刷机，不要插标 `USB-OTG` 的那个（直连
   GPIO19/20 原生 USB，PlatformIO 找不到串口）：

   ```bash
   cd firmware
   ./.venv-pioarduino/bin/pio run -t upload     # 刷入
   ./.venv-pioarduino/bin/pio device monitor    # 串口日志（115200）
   ```

   本机实测 `COM` 口识别为 `/dev/tty.usbmodem5C941486341`（原生 USB CDC，
   免驱动）。若找不到串口：确认插的是 `USB`/`COM` 口而非 `USB-OTG` 口；
   板子先按住 BOOT 键再插 USB（进下载模式）；部分板走外置 CH340/CP210x
   桥接芯片，需装对应驱动。

5. **电脑上启动 daemon**：`cd daemon && python3 -m aicube_daemon`，
   摆件应在几秒内自动发现并出画面。

## 预期效果

- 上电：开机动画（YOY 字标淡入放大后定格，等到 daemon 首帧才淡出，节日换色），
  动画本身不依赖网络，但定格期间同时在连 WiFi、等首帧；
- 断开 daemon 超 30 秒、或开机等首帧超 15 秒：等待画面（A5，"等待电脑连接…"
  + 时钟，不显示过期数据）——正常冷启动看不到它；
- 收到状态帧后按 `page` 渲染：总览田字格（品牌色发光边框 / YOY 字母脸表情 /
  上下文 LED 进度条 ≥80% 变红 / ×N 角标）、对话字幕、默认屏保；
- 右上角实时网速状态栏（电量由横幅提醒，不占状态栏）、左上角地区 / 天气 / 温度状态栏；
- **对话页不显示任何页眉页脚**：字幕要满屏，外框会压住字（规则收在 `pages/page_chrome.h`）；
- 背光跟随 daemon 推的 `brightness`（23:00~7:00 自动变暗，硬件 PWM 调光）；
- 电量横幅覆盖：≤20% 红色闪烁「请充电」/ 100% 绿色「请拔充电器」；
- 夜间只靠整屏背光变暗表达，不画角标。

## UI 基准：一比一还原 web/cube_preview.html

渲染代码已按预览页一比一还原：田字格布局（1 整屏 / 2 对切 / 3~4 田字格）、
品牌色发光边框、LED 分段上下文条、琥珀色 48px 数码钟、全局右上角系统状态栏、顶部电量横幅、开机动画。

- **表情脸**是 Press Start 2P 像素字体写的 YOY 字母脸（`face` 模块），字母帧与
  预览页的 MOOD_FRAMES / CHAT_FRAMES 一一对应（工作 YOY/YoY、冒汗 Y0Y、报错 YxY、
  睡眠 yoy），预览页的每段 CSS 动画都逐条翻译成了 `lv_anim`；
- **中文字段**（日期星期 / 城市名 / 天气现象 / 对话字幕 /
  横幅文案）使用内嵌 Noto Sans SC 12px/14px 点阵字库（GB2312 全字符集，2bpp）。

## 已知取舍（正式版补齐）

- 表情是像素字体拼的 YOY 字母脸（4 种情绪 + 对话三态），真正的位图精灵动画等
  UI 设计稿定稿后再升级；
- 天气只显示温度数字和城市名，天气图标/现象图标待字库或位图资源；
- 屏保星星闪烁为简单呼吸动画，精细帧动画待后续排期。

## 首次点屏排查记录（2026-07-15，已解决）

**结果**：整条链路首次跑通——**屏幕点亮 → WiFi 连接 → 发现 daemon →
TCP 收帧 → 渲染总览页**。摆件（10.217.136.89）经 UDP 广播发现同子网 daemon
（电脑 10.217.136.51），TCP :8462 建连收帧，屏上正常显示总览页
（`CLAUDE` 品牌格 + 上下文进度条 + 底部时间）。

**曾遇到的两个坎，都已解决**：

1. **白屏 / 花屏（接触不良，非接线接错）**：用力把屏那排 8 针往一侧按住时
   显示才正常 → 排针焊点虚焊/杜邦母头夹不紧，SPI 信号时通时断。引脚定义与
   接线表全对，无需改 `tft_setup.h`。**根治**：重新补焊 8 针排针 / 换杜邦线，
   之后不施压也稳定出彩条。
2. **一直 "Waiting for daemon"**：屏和 WiFi 都正常，只是**电脑上 daemon 没跑**
   （同子网，无需改网络）。启动 `python3 -m aicube_daemon` 后摆件几秒内自动发现并建连。

**排查过程留档**（据现象逐步收敛，供后续同类问题参考）：

- 电源与背光正常——背光能亮，说明 VCC/GND/BLK(14) 供电+背光链路通；
- `tft.init()` 没崩——`backlightInit()` 在 `tft.init()` 之后，背光既然亮了就
  说明初始化没触发 `StoreProhibited`，软件侧 SPI 端口坑（`USE_HSPI_PORT`）
  不是本次原因，故障落在物理层；
- 故障范围先锁定 SPI 四根信号+复位线（MOSI11/SCLK12/DC8/CS10/RST9），
  最终确认是**这排针的机械接触**问题，而非某根接反。

**后续（已闭环）**：屏幕 8 针排针已补焊完成（2026-07 下旬，装配进度见
docs/硬件/硬件方案.md），不施压、晃动板子均稳定不花屏，根治完成。

## 品牌色渲染排查记录（2026-07-18，已解决）

**症状**：总览页卡片背景/表情图标发光边框看起来不是品牌色（该橙看着像蓝/紫，
该青绿看着像黄绿），拍照对比 `web/cube_preview.html` 越看越不对。

**排查走了不少弯路，记下来给下次同类问题参考**：

1. 一开始怀疑 `tft_setup.h` 没声明面板色序，`ST7789_Defines.h` 默认按 RGB
   初始化 MADCTL，而这块面板实际走线是 BGR——**这个是真问题**，`tft_setup.h`
   已加 `#define TFT_RGB_ORDER TFT_BGR`（不加的话纯色测试都会红蓝对调，加了之后
   纯红/绿/蓝三原色直发屏幕验证过是对的）。
2. 中间怀疑过 LVGL 建离屏合成层失败（`LV_COLOR_SCREEN_TRANSP` 未开）、渐变没
   开抖动导致条带（`LV_DITHER_GRADIENT` 未开）、320×40 分块缓冲导致渐变被切成
   多段重复——这三个**都顺手修了**（`lv_conf.h` 两个开关 + `lvgl_setup.cpp` 缓冲区
   改成整屏 76800px），是合理的加固，但事后看**都不是本次症状的根因**。
3. 最后用代码在电脑上跑了一遍 `lv_color_mix()` 的位运算算法（不是猜，是照着
   LVGL 源码在 Python 里重算），确认总览页卡片背景色**算出来的数值本身完全正确**
   （品牌橙混出暗棕色、品牌青绿混出暗青色，色相都对）。
4. **真正原因**：手机拍摄这种暗色小屏幕时白平衡/压缩会明显跑偏，暗色调越低
   饱和度拍出来越容易发蓝发紫——肉眼直接看屏幕确认颜色其实一直是对的。**排查
   多轮照片得出的"颜色不对"结论本身就不可靠**，只是当时没意识到。

**留下的两处改动**（原因见上，不是纯粹的"改回去"）：

- `page_overview.cpp`：卡片背景混色比例从 20%（`mix=51`）提到 ~45%
  （`mix=115`），并把渐变换成纯色——原比例太暗，拍照/弱光下确实分不清品牌色，
  提高比例更稳妥；去掉渐变顺带避免了分块缓冲相关的潜在条带风险。
- `tft_setup.h` 的 `TFT_RGB_ORDER TFT_BGR` 保留（第 1 点里唯一确认为真的问题）。

**教训**：诊断暗色/低饱和度的真机渲染问题时，**优先让人肉眼直接确认，而不是
纯靠拍照反复对比**——照片在这种场景下的误导性比想象中大得多。

**后记（渐变的最终结论）**：后来又按预览页把渐变背景加回来试过一轮，肉眼可见
方格/色带纹理。给 flush 回调加了像素 RLE 转储（串口触发全屏重绘后逐行/逐列
dump），确认渲染缓冲区里的渐变本身完全干净（列向单调平滑、行内全等）——纹理
是 RGB565 色深的固有限制：约 30 个中间色画 240 行渐变，必现横向色带；有序抖动
把色带换成棋盘格，误差扩散换成颗粒，三种都可见。最终决定 UI 不用大面积渐变，
工作中卡片改纯色（品牌色 45% 混入底色），`cube_preview.html` 已同步。

## 后续项（点屏后已完成）

- ~~总览页上下文显示 `0%`~~ → **Codex 已接实时数据**：daemon 旁路读取
  `~/.codex/sessions/**/rollout-*.jsonl`，摆件按 Codex 日志中的 token_count 显示上下文%；
  Claude 改为旁路读取 `~/.claude/projects/**/*.jsonl`，日志没有可靠的上下文窗口分母，
  Claude 上下文% 暂为 `0`；
- ~~daemon 需手动启动~~ → **已配开机自启**：LaunchAgent
  `~/Library/LaunchAgents/com.aicube.daemon.plist`（`/usr/bin/python3 -m
  aicube_daemon`，`RunAtLoad`+`KeepAlive`，日志在
  `~/Library/Logs/aicube-daemon.{out,err}.log`）。登录即起、崩溃自拉起。
  管理：`launchctl {bootout|bootstrap|kickstart} gui/$(id -u)/com.aicube.daemon`。

## 工具链

PlatformIO 装在 `~/.venvs/platformio`（brew 装失败改用了 pip venv 方式）。
