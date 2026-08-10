# 技术方案-AP配网与OTA在线升级

> 覆盖需求：E1 AP 配网（2026-07-19 真机实测通过）、E5 OTA 在线升级
> （ADR-0005，已实现）。两者共同构成摆件「不插线也能活」的运维闭环。
> 状态：已实现。

## 1. 需求概述

### 1.1 做什么

| 需求 | 解决的问题 | 形态 |
|---|---|---|
| E1 AP 配网 | 摆件出厂/换网络时如何拿到 WiFi 凭据 | 热点 `YOY-SETUP` + 强制门户网页选网，凭据存 NVS |
| E5 OTA 在线升级 | 改一行 UI 就要插 USB 刷机 | 采集器当分发通道，摆件自动下载安装，失败自动回滚 |

配网让**第一次联网**不用连电脑，OTA 让**后续每一次迭代**不用连电脑。

### 1.2 范围边界

- **做**：AP 热点 + 强制门户 + NVS 凭据 + 长按重新配网；固件发布动作、内容寻址
  版本判定、下载安装、健康检查回滚、失败黑名单、开机版本上报、升级页。
- **不做**：BLE 配网（E6，待排期）；固件签名验签（**明确推迟**，见 §7）；
  Web 控制台（E7，待排期）；自动发现采集器（E2，计划内）。

### 1.3 两条已定的边界决策

1. **配网是唯一的 WiFi 配置入口。** 写死凭据已从代码中删除（commit `1cc37ed`）——
   留一个后门就永远不会认真对待配网体验。
2. **发布是显式动作，编译不算发布。** 编译产物待在 `.pio` 里对摆件不可见，
   必须跑一次 `python3 -m aicube_daemon publish`。否则「Claude 编译一次」就等于
   「桌上那台设备被刷一次」，与「刷机由用户自己做」的约定直接冲突。

## 2. 流程

### 2.1 开机与配网入口

```mermaid
flowchart TD
  A[上电 setup] --> B[otaBoot 判定上次升级结果]
  B --> C[读 NVS 命名空间 aicube 的 ssid pass]
  C --> D{有凭据}
  D -->|否| E[直接进配网模式]
  D -->|是| F[STA 连接, 单次超时 15 秒]
  F --> G{连上}
  G -->|是| H[进入正常运行: UDP 发现 + TCP 收帧]
  G -->|否| I{连续失败次数 >= 3}
  I -->|是| E
  I -->|否| F
  H --> J{按钮长按 1 秒}
  J -->|是| E
```

### 2.2 配网门户

```mermaid
flowchart TD
  A[provisioningRun 阻塞循环] --> B[WiFi 切 AP_STA 模式]
  B --> C[softAP 开热点 YOY-SETUP]
  C --> D[DNSServer 53 端口全域名解析到自己]
  D --> E[WebServer 80 端口]
  E --> F[GET / 返回门户页 PORTAL_PAGE]
  E --> G[GET /scan 扫描周围网络返回 JSON]
  E --> H[POST /save 校验并写 NVS]
  E --> I[其余请求 302 回首页, 触发手机强制门户弹窗]
  G --> J[同名 SSID 只留最强, 按 RSSI 降序, 上限 15 条]
  H --> K{ssid 长度 1 到 32 且 pass 不超过 64}
  K -->|否| L[400 bad ssid pass]
  K -->|是| M[写 NVS, 返回 ok]
  M --> N[等 1500ms 让响应发回手机]
  N --> O[ESP.restart 用新凭据启动]
  A --> P{5 分钟无人配网}
  P -->|是| Q[重启, 重新开配网热点]
```

### 2.3 OTA 发布与升级

```mermaid
flowchart TD
  A[pio run 编译产出 firmware.bin] --> B[python3 -m aicube_daemon publish]
  B --> C[拷进 daemon dist, 算 SHA256, 写 manifest.json]
  C --> D[状态帧 firmware 字段带上 sha256 size version port]
  D --> E[摆件收到帧]
  E --> F{firmware 为 null}
  F -->|是| G[跳过, 没发布过]
  F -->|否| H{sha256 与本机当前一致}
  H -->|是| G
  H -->|否| I{该 sha256 在黑名单里}
  I -->|是| G
  I -->|否| J[暂存 offer, 等开机幕布撤掉]
  J --> K[NVS 记录 正在尝试 SHA x 第 n 次]
  K --> L[切升级页, 进度 0, 显示 别拔电]
  L --> M[HTTP GET 摆件所连 daemon IP 的 8465 firmware.bin]
  M --> N{下载与写入成功}
  N -->|否| O[升级页失败态交代原因 8 秒后放行]
  N -->|是| P[重启进入新固件]
```

### 2.4 健康检查、回滚与黑名单

```mermaid
flowchart TD
  A[新固件启动, 处于待验证状态] --> B[otaTick 每轮检查]
  B --> C{120 秒内连上 WiFi}
  C -->|是| D[esp_ota_mark_app_valid_cancel_rollback 标记有效]
  C -->|否| E[主动复位, bootloader 自动回滚到旧固件]
  D --> F[POST 8465 device 上报 version sha256 just_upgraded]
  E --> G[旧固件开机]
  G --> H{NVS 里有未完成的尝试记录且自己仍是旧版本}
  H -->|是| I[判定上次失败, 计数加一]
  H -->|否| J[正常运行]
  I --> K{累计次数 >= 2}
  K -->|是| L[把该 sha256 拉黑, 上报 blacklisted]
  K -->|否| M[允许下次再试一遍]
```

## 3. 架构设计

OTA 的四条选型决策（完整论证见 `docs/adr/0005-OTA在线升级.md`）：

**① 通道走采集器，不走 ArduinoOTA、不让摆件直连公网。**
采集器不只是开发工具，它是产品必需件（每个用户电脑上都会有一份）。自用阶段它从
本地读固件，产品化后同一处改成拉 GitHub Release，**摆件侧一行不用改**。
ArduinoOTA 当天就能用，但没有版本协商也没有像样的鉴权，产品化时整套要丢掉重写。

**② 控制帧走现有 TCP，二进制走 HTTP。**
现有 TCP 是「一行一个 JSON、`\n` 分隔」的文本通道，1.8MB 固件 base64 后是 2.4MB 的
**一行**，固件的定长行缓冲会直接爆。所以状态帧只多带一个 `firmware` 字段，
二进制交给采集器已有的 HTTP 端口——断点、超时、分片这些 HTTP 白送的不必在 TCP 上重造。

**③ 版本判定用 `.bin` 的 SHA256，不用版本号也不用 git hash。**
内容寻址，产物变一个字节 hash 就变，不存在「忘记 bump 所以没推送」。git hash 在
自用阶段是错的：未提交的改动算不出新版本，而「改完还没 commit 就想推一版」恰恰是
自用最高频的场景。人类可读的 `version` 串仅供显示与日志。

**④ 健康标准是「连上 WiFi」，不是「连上采集器」，也不是「渲染出首帧」。**
最致命的故障不是崩溃（回滚兜得住），而是**能正常开机但连不上网**——那样它永远
收不到下一版，OTA 通道把自己焊死，只能插 USB。而采集器没跑是用户电脑的状态，
不该判一个好固件死刑。超时取 120 秒，覆盖路由器慢启动。

```mermaid
flowchart TD
  A[firmware pio run] --> B[daemon publish 显式发布]
  B --> C[dist 目录 + manifest.json]
  C --> D[状态帧 firmware 字段 走 TCP 8462]
  C --> E[GET firmware.bin 走 HTTP 8465]
  D --> F[摆件 ota 模块比对 sha256]
  F --> E
  E --> G[Update 写入备用分区 app0 或 app1]
  G --> H[重启, bootloader 待验证]
  H --> I[连上 WiFi 则 mark valid, 否则回滚]
  I --> J[POST device 8465 上报结果]
```

## 4. 模块设计

| 模块 | 文件 | 职责 |
|---|---|---|
| 配网 | `firmware/src/network/wifi_provisioning.h/.cpp` | AP + DNS 劫持 + 门户 + NVS 读写；`provisioningRun()` 不返回 |
| 门户页 | `web/portal_preview.html` → `firmware/src/portal_page.h` | **唯一事实来源是 docs 那份**；编译期由 `tools/gen_portal_page.py` 生成，生成文件已 gitignore，不要手改 |
| OTA 客户端 | `firmware/src/ota.h/.cpp` | `otaBoot` / `otaTick` / `otaOffer` 三个钩子 |
| 待升级描述 | `firmware/src/ota_offer.h` | 值类型，不依赖 `Arduino.h`，故可进主机端测试 |
| 升级页 | `firmware/src/pages/page_ota.h/.cpp` | 进度条 + 「别拔电」+ 失败态，全屏接管（页眉页脚一并让位） |
| 固件分发 | `daemon/aicube_daemon/use_cases/publish_firmware.py` + `adapters/repositories/firmware_store.py` | `publish` 动作、SHA256、manifest、帧字段 |
| 设备口 | `daemon/aicube_daemon/adapters/controllers/device_server.py` | `:8465` 绑 `0.0.0.0`，`GET /firmware.bin` 与 `POST /device` |

### 4.1 三个 OTA 钩子的调用时机

| 钩子 | 时机 | 约束 |
|---|---|---|
| `otaBoot()` | `setup()` 早期调一次 | 必须在联网前调——它不依赖网络 |
| `otaTick()` | `loop()` 每轮调 | 管健康检查与开机上报 |
| `otaOffer()` | 发现采集器发布了新固件时 | **一旦决定升就阻塞到装完（几十秒）** |

`otaOffer()` 的调用时机是有讲究的：屏幕必须能**立刻**归升级页所有。因此
不能在开机动画幕布底下调（幕布挂在 `lv_layer_top()`，会把升级页整个盖住），
也不能在解析状态帧的回调里顺手调。`main.cpp` 为此把 offer 先暂存，
等幕布撤掉后再由 `serviceOta()` 发起。

## 5. 代码骨架

```cpp
// firmware/src/network/wifi_provisioning.h
bool provisioningLoadCredentials(String &ssid, String &pass);
void provisioningRequest();     // 长按按钮请求重新配网
bool provisioningRequested();
bool provisioningActive();
void provisioningRun();         // 阻塞循环，不返回

// firmware/src/ota.h
enum class OtaPhase { Idle, Downloading, Failed };

void otaSetUiHook(void (*hook)());   // 逻辑层不认识 UI，切页由 main.cpp 决定
void otaBoot();
void otaTick(uint32_t nowMs, bool wifiConnected);
void otaOffer(const OtaOffer &offer);

OtaPhase otaPhase();
int otaProgressPercent();       // 0-100，仅 Downloading 期间有意义
const char *otaFailReason();    // 中文，仅 Failed 期间有意义
```

```python
# daemon/aicube_daemon/use_cases/publish_firmware.py
def publish() -> dict:
    """把 .pio 产物拷进 dist、算 SHA256、写 manifest.json"""

def frame_field():
    """状态帧的 firmware 字段；没发布过返回 None"""
```

## 6. 数据结构

### 6.1 端口分配

| 端口 | 绑定 | 用途 |
|---|---|---|
| TCP `8462` | — | 状态帧推送（采集器 → 摆件，**单向**） |
| HTTP `8463` | `0.0.0.0` | 本机 statusline / `/chat` / `/event` 打点（非本机拒绝）+ 局域网 `/audio` PCM 上行 |
| UDP `8464` | 广播 | 采集器发现信标，魔数 `AICUBE1`，每 2 秒一次 |
| HTTP `8465` | `0.0.0.0` | 设备口：`GET /firmware.bin`、`POST /device`（摆件要够得着） |

### 6.2 状态帧 `firmware` 字段

| 键 | 说明 |
|---|---|
| `sha256` | **判定升不升级的唯一依据**（内容寻址） |
| `size` | 字节数 |
| `version` | 人类可读版本串，**仅供显示** |
| `port` | 设备口端口 |
| `path` | 下载路径 |

**不带完整 URL**——摆件用它连着的采集器 IP 自己拼。采集器猜自己的局域网 IP 在
多网卡机器上会猜错。

### 6.3 设备上报

```json
POST :8465/device
{"version": "...", "sha256": "...", "just_upgraded": true,
 "rolled_back": false, "blacklisted": false}
```

这条是必需的：状态帧那条 TCP 是**单向**的，没有上报就无法知道升级到底成没成、
还是悄悄回滚了——除非走过去看屏幕或插串口线，而这正是做 OTA 要消灭的动作。

### 6.4 关键常量

| 常量 | 值 | 位置 | 含义 |
|---|---|---|---|
| `kNvsNamespace` | `"aicube"` | `wifi_provisioning.cpp` | WiFi 凭据命名空间 |
| `kNamespace` | `"aicube-ota"` | `ota.cpp` | OTA 状态命名空间，**刻意与配网分开**——动那个会丢用户已配的 WiFi |
| `kIdleRestartMs` | 5 分钟 | `wifi_provisioning.cpp` | 无人配网则重启重开热点 |
| `kRestartAfterSaveMs` | 1500 | 同上 | 留时间把成功响应发回手机 |
| `kScanMaxNetworks` | 15 | 同上 | 扫描结果上限 |
| `kWifiAttemptTimeoutMs` | 15000 | `network.cpp` | 单次 STA 连接超时 |
| `kWifiFailuresBeforePortal` | 3 | 同上 | 连续失败多少次转配网 |
| `kHealthTimeoutMs` | 120000 | `ota.cpp` | 健康检查窗口（连上 WiFi 才算健康） |
| `kMaxAttempts` | 2 | 同上 | 同一 SHA 失败几次拉黑 |
| `kFailDisplayMs` | 8000 | 同上 | 失败态在屏幕上停留时长 |

## 7. 风险与依赖

| 项 | 说明 | 现有对策 |
|---|---|---|
| 新固件开机即崩，来不及记账 | 靠新固件写失败计数是假的 | **黑名单由旧固件维护**：拉取前先记「正在尝试 SHA x 第 n 次」，下次开机若发现自己仍是旧版本却留着未完成记录，即判定失败，累计 2 次拉黑 |
| 固件能开机但连不上网 | OTA 通道自我焊死，只能插 USB | 健康门槛定在 WiFi，120 秒内没连上就回滚 |
| 编译即刷机 | 与「刷机由用户自己做」的约定冲突 | 发布是显式动作，采集器只看 `dist/` 不看 `.pio` |
| 升级页被开机幕布盖住 | 幕布在 `lv_layer_top()` | offer 暂存，幕布撤掉后再发起 |
| 下载中途采集器掉线 | 几十秒内掉线是常事 | 页面仲裁里**升级页压过等待页**（含失联页） |
| 手改生成的门户页 | `portal_page.h` 是编译产物且已 gitignore，改了会被覆盖 | 只改 `web/portal_preview.html` |
| 改 NVS 命名空间 | 会丢用户已配的 WiFi | 内部代号 `aicube` 不随品牌名变；OTA 另用 `aicube-ota` |
| **签名验签未做** | 当前 SHA256 只承担完整性校验与版本判定，**不防篡改** | 明确推迟且论证过不是单向门：协议是 JSON，随时可加 `sig` 字段，公钥可跟固件下发。当前威胁模型是局域网自用 |
| 第一次仍必须插线 | 设备上跑的固件不含 OTA 客户端，鸡生蛋 | 接受 |
| 依赖关系变强 | 摆件的升级能力绑定在采集器上 | 为「自用与产品化同一条路」付的代价，接受 |

依赖：Arduino 预编译的 ESP32-S3 bootloader 已开 `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`
（回滚机制白送，不用重编 bootloader）；分区表 `default_16MB.csv` 已有 `otadata` 与
`app0`/`app1`（各 6.5MB），固件 1.8MB，余量充足，**无需改动分区表**。

## 9. 验收标准

### E1 配网

1. 全新设备（NVS 无凭据）上电 → 直接进配网模式，手机搜到热点 `YOY-SETUP`。
2. 手机连上热点 → 系统**自动弹出**强制门户（Android `/generate_204`、
   iOS `/hotspot-detect.html` 等探测均被 302 回首页）。
3. 门户页列出周围网络：同名 SSID 只出现一次（保留信号最强的），按信号从强到弱，
   最多 15 条。
4. 填错密码提交 → 保存后重启、连不上、连续 3 次失败后自动回到配网模式。
5. 填对 → 1.5 秒后自动重启并正常联网，重新上电不再需要配网。
6. 正常运行中长按按钮 1 秒 → 立即进配网模式。
7. 进入配网 5 分钟无人操作 → 自动重启并重新开热点。
8. 代码中**不存在任何写死的 WiFi 凭据**。

### E5 OTA

9. `pio run` 之后**不发布** → 摆件不做任何动作（编译不等于发布）。
10. `python3 -m aicube_daemon publish` → 摆件下一帧看到并自动开始升级；
    升级页在进度 0% 时就已接管屏幕，全程显示进度与「别拔电」。
11. 装完重启 → 采集器终端打印设备上报的版本与 `just_upgraded`。
12. 内容未变时重复 publish → 摆件 SHA 一致，**不重复升级**。
13. 故意发一版连不上 WiFi 的固件 → 120 秒后自动回滚到旧版本，旧固件开机后
    在升级页短暂交代失败原因；同一 SHA 第 2 次失败后被拉黑并上报，此后不再尝试。
14. 下载途中拔掉采集器 → 屏幕仍停在升级页，不被失联等待页顶掉。
