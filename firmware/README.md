# 真机固件（最小验证版）

硬件到手当天的快速验证固件：开机彩色测试图 → 连 WiFi → 自动发现 daemon →
渲染总览/时钟/系统/屏保页。正式版按 PLAN.md 阶段三逐步收编（AP 配网、
中文字库、位图表情动画等）。

## 刷机步骤（硬件到货后）

1. **引脚已确认**（2026-07-15，按实物丝印照片核对，见 docs/HARDWARE.md
   「GPIO 引脚分配」）：`include/tft_setup.h` 里的值就是最终值，无需再改；
2. **接屏**（面包板杜邦线，暂只接屏，麦克风/功放/按钮后面阶段再接）：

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

3. **填 WiFi**：改 `include/secrets.h`（已 gitignore）里的 SSID/密码；
4. **USB 连板刷入**：开发板有两个 Type-C 口，丝印标 `USB`/`COM` 的那个
   （经 CH340/CP210x 转串口）用来刷机，不要插标 `USB-OTG` 的那个（直连
   GPIO19/20 原生 USB，PlatformIO 找不到串口）：

   ```bash
   cd firmware
   ~/.venvs/platformio/bin/pio run -t upload     # 刷入
   ~/.venvs/platformio/bin/pio device monitor    # 串口日志（115200）
   ```

   本机实测 `COM` 口识别为 `/dev/tty.usbmodem5C941486341`（原生 USB CDC，
   免驱动）。若找不到串口：确认插的是 `USB`/`COM` 口而非 `USB-OTG` 口；
   板子先按住 BOOT 键再插 USB（进下载模式）；部分板走外置 CH340/CP210x
   桥接芯片，需装对应驱动。

5. **电脑上启动 daemon**：`cd daemon && python3 -m aicube_daemon`，
   摆件应在几秒内自动发现并出画面。

## 预期效果

- 上电：七彩条测试图 2.5 秒（验收：无花屏/漏光）；
- 连上 WiFi 前/断开 daemon 超 30 秒：AICUBE 等待画面（A5，不显示过期数据）;
- 收到状态帧后按 `page` 渲染：总览田字格（品牌色边框/极简表情/上下文进度条
  ≥80% 变红/×N 角标）、时钟大字+温度、系统 CPU/内存条、夜间屏保；
- 背光跟随 daemon 推的 `brightness`（23:00~7:00 自动变暗，A7）。

## UI 基准：一比一还原 docs/sim_cube_preview.html

渲染代码（`src/main.cpp`）已按预览页一比一还原：田字格布局（1 整屏 /2 对切 /
3~4 田字格）、品牌色发光边框、LED 分段上下文条、琥珀色 Font7 数码钟、系统页
CPU/MEM 双数值卡 + 分段条 + 电量图标、顶部电量横幅、开机动画（A11）。
受内置字库限制的两类按「绘图近似」处理（已与用户确认的方案）：

- **表情脸**用圆点+弧线绘制仿真 `•‿•`/`◕‿◕`/`•⌓•`/`-_-`/`>_<`（`drawFaceBox()`），
  与 `daemon/sim_cube.py` 的 `ROBOT_FACES` / daemon 的 mood 语义一一对应；
- **中文字段**（城市/天气现象/内存/小智/横幅文案）暂以英文或数字近似。

**依赖**：日期用 daemon 额外提供的 ASCII 字段 `date_ascii`（如 `07-15 WED`，见
`daemon/aicube_daemon/frame.py`），因为固件无中文字库画不了 `周三`。改 daemon 后
需重启服务（`launchctl kickstart -k gui/$(id -u)/com.aicube.daemon`）才会推该字段。

## 已知取舍（正式版补齐）

- **无中文字库**：中文字段暂以英文/数字近似（需生成 vlw 中文字库，另行排期）；
  天气页因此只显示温度数字，城市名/现象待字库；
- 配网是硬编码 WiFi，AP 配网（E1）后续替换；
- 表情是绘图仿真的符号脸，6-8 帧位图动画等 UI 设计稿定稿。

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

**后续项（点屏后已一并做掉）**：

- ~~总览页上下文显示 `0%`~~ → **已接实时数据**：`~/.claude/settings.json` 的
  `statusLine.command` 已指向 `daemon/hooks/claude-statusline-forward.sh`
  （异步 POST statusLine JSON 到 daemon `:8463` 后再原样调用原
  `statusline-command.sh`，显示零改动），摆件现按真实会话上下文% 显示；
- ~~daemon 需手动启动~~ → **已配开机自启**：LaunchAgent
  `~/Library/LaunchAgents/com.aicube.daemon.plist`（`/usr/bin/python3 -m
  aicube_daemon`，`RunAtLoad`+`KeepAlive`，日志在
  `~/Library/Logs/aicube-daemon.{out,err}.log`）。登录即起、崩溃自拉起。
  管理：`launchctl {bootout|bootstrap|kickstart} gui/$(id -u)/com.aicube.daemon`。

**排查过程留档**（据现象逐步收敛，供后续同类问题参考）：

- 电源与背光正常——背光能亮，说明 VCC/GND/BLK(14) 供电+背光链路通；
- `tft.init()` 没崩——`backlightInit()` 在 `tft.init()` 之后（`src/main.cpp:359→361`），
  背光既然亮了就说明初始化没触发 `StoreProhibited`，软件侧 SPI 端口坑
  （`USE_HSPI_PORT`）不是原因，故障落在物理层；
- 故障先锁定 SPI 四根信号+复位线（MOSI11/SCLK12/DC8/CS10/RST9），最终确认是
  排针机械接触问题，而非某根接反。

**排查过程留档**（据现象逐步收敛，供后续同类问题参考）：

- 电源与背光正常——背光能亮，说明 VCC/GND/BLK(14) 供电+背光链路通；
- `tft.init()` 没崩——`backlightInit()` 在 `tft.init()` 之后（`src/main.cpp:359→361`），
  背光既然亮了就说明初始化没触发 `StoreProhibited`，软件侧 SPI 端口坑
  （`USE_HSPI_PORT`）不是本次原因，故障落在物理层；
- 故障范围先锁定 SPI 四根信号+复位线（MOSI11/SCLK12/DC8/CS10/RST9），
  最终确认是**这排针的机械接触**问题，而非某根接反。

**待办（根治，别靠一直按着用——一松手/一震动就又花屏，装外壳必然复发）**：

1. **重新补焊屏幕 8 针排针**（最治本）：逐个焊点重新加热吃锡，焊后针脚稳、
   焊点饱满发亮；
2. 或换新杜邦线 / 插到排针更靠根部位置 / 换面包板插排（备用线充足）；
3. **验证**：处理后**不施加任何按压**，重启看开机 2.5 秒七彩条——晃动板子
   也稳定不花屏，才算真的好。

> 补焊/换线后回来更新：记下最终怎么修好的，并把标题改为「已解决」。

## 工具链

PlatformIO 装在 `~/.venvs/platformio`（brew 装失败改用了 pip venv 方式）。
