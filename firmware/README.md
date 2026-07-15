# 真机固件（最小验证版）

硬件到手当天的快速验证固件：开机彩色测试图 → 连 WiFi → 自动发现 daemon →
渲染总览/时钟/系统/屏保页。正式版按 PLAN.md 阶段三逐步收编（AP 配网、
中文字库、位图表情动画等）。

## 刷机步骤（硬件到货后）

1. **确认引脚**：拍开发板正反面丝印照片核对（见 docs/HARDWARE.md），
   然后回填 `include/tft_setup.h` 里的占位 GPIO；
2. **接屏**（面包板杜邦线，暂只接屏，麦克风/功放/按钮后面阶段再接）：

   | 屏引脚 | 接到 | 占位 GPIO |
   |---|---|---|
   | VCC | 3V3 | - |
   | GND | GND | - |
   | SCL | TFT_SCLK | 12 |
   | SDA | TFT_MOSI | 11 |
   | RES | TFT_RST | 9 |
   | DC | TFT_DC | 8 |
   | CS | TFT_CS | 10 |
   | BLK | TFT_BL | 14 |

3. **填 WiFi**：改 `include/secrets.h`（已 gitignore）里的 SSID/密码；
4. **USB 连板刷入**：

   ```bash
   cd firmware
   ~/.venvs/platformio/bin/pio run -t upload     # 刷入
   ~/.venvs/platformio/bin/pio device monitor    # 串口日志（115200）
   ```

   若找不到串口：板子先按住 BOOT 键再插 USB（进下载模式）；部分板需装
   CH340/CP210x 驱动。

5. **电脑上启动 daemon**：`cd daemon && python3 -m aicube_daemon`，
   摆件应在几秒内自动发现并出画面。

## 预期效果

- 上电：七彩条测试图 2.5 秒（验收：无花屏/漏光）；
- 连上 WiFi 前/断开 daemon 超 30 秒：AICUBE 等待画面（A5，不显示过期数据）;
- 收到状态帧后按 `page` 渲染：总览田字格（品牌色边框/极简表情/上下文进度条
  ≥80% 变红/×N 角标）、时钟大字+温度、系统 CPU/内存条、夜间屏保；
- 背光跟随 daemon 推的 `brightness`（23:00~7:00 自动变暗，A7）。

## 已知取舍（正式版补齐）

- **无中文字库**：日期、天气描述、横幅文案、对话字幕等中文字段暂以英文/
  数字近似（需生成 vlw 中文字库，另行排期）；
- 配网是硬编码 WiFi，AP 配网（E1）后续替换；
- 表情是极简线条脸，6-8 帧位图动画等 UI 设计稿定稿。

## 工具链

PlatformIO 装在 `~/.venvs/platformio`（brew 装失败改用了 pip venv 方式）。
