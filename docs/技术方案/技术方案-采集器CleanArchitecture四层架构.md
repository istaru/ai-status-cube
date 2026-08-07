# 采集器（daemon）Clean Architecture 四层架构技术方案

## 1. 需求概述

采集器 `daemon/aicube_daemon/` 是跑在电脑上的常驻程序，收集 Claude Code / Codex /
Grok / Gemini 的会话状态、天气、系统信息，组装成状态帧通过局域网推送给 YOY 摆件。
**只负责数据源的收集与发送，不做渲染。**

本方案描述其现行架构：从扁平模块重构为 **Clean Architecture 四层同心圆**，目标是让
业务规则（状态判定、组帧、横幅滞回）与技术栈（socket / subprocess / urllib / 文件系统）
彻底解耦，换数据源或换推送方式时业务规则纹丝不动。

核心约束：

- **依赖规则**：源代码依赖只能从外向内。内层不认识外层，跨层调用一律走抽象端口。
- **零第三方依赖**：仅用 Python 3.9+ 标准库（`abc.ABC` + `@abstractmethod` 做依赖倒置）。
- **运行契约不变**：`python3 -m aicube_daemon` 跑采集器；`python3 -m aicube_daemon publish`
  发布固件。
- **协议契约不变**：TCP :8462 每秒推一行状态帧 JSON，字段形状由契约测试锁定。
- **无 `__init__.py`**：整个包用 PEP 420 命名空间包，目录即层，不存在隐形转发层。

当前规模（2026-07-27 实测）：`aicube_daemon/` 共 37 个模块 1717 行，测试 256 行；
单元 16 例 + 集成 4 例全部通过。

范围边界：

| 做 | 不做 |
|---|---|
| daemon 内部按四层重排、补依赖倒置端口 | 改状态帧协议字段、改采集/推送行为 |
| 组合根统一装配、注入具体实现 | 引入第三方 DI 框架或依赖 |
| 同步 README / CONTEXT 结构说明 | 固件（firmware/）侧改动 |

## 2. 流程

### 2.1 主循环：采集 → 组帧 → 推送

```mermaid
flowchart TD
    A[主循环 每PUSH_INTERVAL秒] --> B[ToolStatusFeed.poll 各工具状态]
    A --> C[WeatherProvider.get 天气]
    A --> D[SystemMonitor.get 系统快照]
    A --> E[ChatFeed.get 字幕]
    B --> F[组装FrameData]
    C --> F
    D --> F
    E --> F
    F --> G[BuildStateFrame 组帧]
    G --> H[FirmwareCatalog.frame_field 注入固件字段]
    H --> I[StatePublisher.broadcast]
    I --> J[FrameSerializer 编成JSON行]
    J --> K[TCP 8462 写给所有已连接摆件]
```

### 2.2 入站事件：HTTP 载荷 → 用例 → 路由

```mermaid
flowchart TD
    A[HTTP接收 0.0.0.0:8463] --> B{路径与来源校验}
    B -->|/statusline| C[IngestController.statusline]
    B -->|/event| D[IngestController.event]
    B -->|/chat| E[IngestController.chat]
    B -->|/audio| L[IngestController.audio]
    C --> F[IngestStatusLine 用例]
    D --> G[MarkToolError 用例]
    E --> H[IngestChat 用例]
    L --> M[IngestAudio 用例]
    F --> I[CollectorGroup 路由给claude采集器]
    G --> J[CollectorGroup 按工具路由报错打点]
    H --> K[ChatService 聚合成字幕页数据]
    M --> N[AudioService 校验并落盘 WAV]
```

## 3. 架构设计

### 3.1 四层同心圆

```mermaid
graph TB
    subgraph L1[entities 企业业务规则]
        E1[ToolStatus]
        E2[CollectorState]
        E3[display_rules]
        E4[chat_log]
        E5[firmware_release]
    end
    subgraph L2[use_cases 业务用例与接口]
        U1[interfaces 抽象端口]
        U2[BuildStateFrame]
        U3[RunDaemonLoop]
        U4[ingest]
        U5[publish_firmware]
    end
    subgraph L3[adapters 接口适配器与具体实现]
        A1[controllers 入站HTTP]
        A2[repositories 固件持久化]
        A3[collectors 数据源]
        A4[gateways 系统与外部网关]
        A5[services 推送发现字幕]
    end
    subgraph L4[frameworks 应用组装]
        F1[dependencies 依赖注入工厂]
    end
    L4 --> L3
    L3 --> L2
    L2 --> L1
```

### 3.2 分层职责

| 层 | 目录 | 职责 | 依赖 |
|---|---|---|---|
| ① 企业业务规则 | `entities/` | 纯领域对象与规则，零 I/O、零时钟、不 import config | 仅标准库 |
| ② 业务用例+接口 | `use_cases/` | 编排实体完成一次应用动作；`interfaces.py` 定义抽象端口 | 只依赖 ① 与 `interfaces`（不 import config）|
| ③ 接口适配器+具体实现 | `adapters/` | 格式转换与具体实现，含真正碰 socket/subprocess/urllib/fs 的代码，按 controllers/repositories/collectors/gateways/services 归类 | 依赖 ① 与 ② 的端口 |
| ④ 框架与组装 | `frameworks/` | `dependencies.py` 依赖注入工厂＝组合根，唯一装配 ③→② 并运行处 | 依赖全部内层 |

### 3.3 依赖倒置端口一览

用例只认端口；具体实现都在第 ③ 层 `adapters/` 的各子目录，由组合根注入。

| 端口（`use_cases/interfaces.py`） | 关键方法 | 具体实现 | 所在子目录 |
|---|---|---|---|
| `ToolStatusFeed` / `ToolStatusRegistry` | `poll` / `ingest_statusline` / `mark_error` | `CollectorGroup` | `adapters/collectors/` |
| `WeatherProvider` | `get` | `WeatherGateway` → `OpenMeteoSource` | `adapters/gateways/` |
| `SystemMonitor` | `get` | `SysMonGateway` → `PlatformSystemProbe` | `adapters/gateways/` |
| `ChatFeed` | `get` / `ingest` | `ChatService` → `ChatLog` | `adapters/services/` |
| `FirmwareCatalog` | `frame_field` | `DiskFirmwareCatalog` → `DiskFirmwareStore` | `adapters/repositories/` |
| `StatePublisher` | `broadcast` | `TcpPushServer`（push_service）| `adapters/services/` |
| `FirmwareStore` | `publish` | `DiskFirmwareStore` | `adapters/repositories/` |
| `ProcessProbe` | `is_alive` | `CachedProcessProbe` → `ProcessList` | `adapters/gateways/` |
| `Clock` | `now` / `now_dt` / `sleep` | `SystemClock` | `adapters/gateways/` |

> 全部端口集中在 `use_cases/interfaces.py`（108 行，9 个端口）。业务阈值（昼夜/亮度/电量）
> 不走端口，而是经 `FrameSettings` 数据对象由组合根从 `config` 读出后注入用例——内层因此
> 完全不碰 config。
>
> 实现类允许有端口以外的公开方法，但只准外层用：例如 `DiskFirmwareCatalog.load_manifest()`
> 只被组合根的启动日志调用（打印「已发布固件 vX (sha, 大小)」），用例侧仍只认 `frame_field()`；
> `DiskFirmwareStore` 的 `bin_exists()` / `read_bin()` 同理，只给 OTA 设备口驱动用。

## 4. 模块设计

### 4.1 目录结构

```
aicube_daemon/                  # 无 __init__.py：PEP 420 命名空间包
├── config.py           # 全局配置；只被 adapters/frameworks 读取，内层不 import
├── main.py / __main__.py   # 入口薄壳（__main__ 解析 publish 子命令）
├── entities/           # ① 企业业务规则（纯逻辑，零 I/O、零时钟、不 import config）
│   ├── tool_status.py       # ToolStatus / SessionInfo
│   ├── collector_state.py   # CollectorState.aggregate 状态/表情推导
│   ├── display_rules.py     # brightness_for / pick_page / BatteryBanner
│   ├── chat_log.py          # 字幕聚合状态机（无锁、无时钟）
│   └── firmware_release.py  # is_publishable / to_frame_field
├── use_cases/          # ② 业务用例 + 接口定义
│   ├── interfaces.py        # 9 个抽象端口＝依赖倒置边界
│   ├── build_state_frame.py # 组一帧（FrameSettings 注入阈值）
│   ├── run_loop.py          # 主循环节拍（Clock 注入时间）
│   ├── ingest.py            # 四条入站用例
│   └── publish_firmware.py  # 发布固件
├── adapters/           # ③ 接口适配器 + 具体实现
│   ├── controllers/         # 入站 HTTP
│   │   ├── ingest_controller.py / ingest_server.py    # statusline/event/chat/audio
│   │   └── device_controller.py / device_server.py    # OTA 设备口
│   ├── repositories/        # 固件产物持久化
│   │   ├── firmware_catalog.py  # 读盘取 manifest，套发布规则
│   │   └── firmware_store.py    # 磁盘拷贝/算 SHA256/读写 manifest
│   ├── collectors/          # 数据源采集器
│   │   ├── base.py              # Collector 抽象基类（依赖 ProcessProbe 端口）
│   │   ├── claude.py / codex.py / gemini.py / grok.py
│   │   └── collector_group.py   # 聚合成 ToolStatusRegistry
│   ├── gateways/            # 外部/系统网关（网关 + 原始 I/O 同处）
│   │   ├── weather_gateway.py / weather_source.py
│   │   ├── sysmon_gateway.py  / system_probe.py
│   │   ├── process_probe.py   / process_list.py
│   │   └── system_clock.py       # 实现 Clock 端口
│   └── services/            # 其他服务
│       ├── push_service.py      # TCP 状态推送（实现 StatePublisher）
│       ├── beacon_service.py    # UDP 发现广播
│       ├── chat_service.py      # 包 ChatLog + 线程锁 + 时钟
│       └── frame_serializer.py  # 帧 dict → JSON 行
└── frameworks/         # ④ 框架配置与应用组装
    └── dependencies.py      # 依赖注入工厂＝组合根，唯一装配处

tests/
├── unit/test_frame.py                 # 只测 entities 与 use_cases（16 例）
└── integration/test_collector_group.py # 测 adapters 层（4 例）
```

> 截图式标准布局里 `adapters/` 常带 `models.py`（ORM）；本项目不落数据库故省略。

各层规模（行数，用来看重心是否合理——业务规则薄、技术细节厚是预期的）：

| 层 | 行数 | 占比 | 说明 |
|---|---|---|---|
| ① entities | 192 | 11% | 规则本身很薄，正是目标 |
| ② use_cases | 300 | 17% | 其中 interfaces.py 108 行是端口定义 |
| ③ adapters | 1042 | 61% | gateways 357（三平台命令差异最厚）、collectors 301 |
| ④ frameworks | 92 | 5% | 组合根一个文件 |
| config + 入口 | 91 | 5% | — |

### 4.2 关键设计取舍

| 取舍点 | 说明 |
|---|---|
| 进程探测走端口 | 采集器不直接调具体实现，改依赖 `ProcessProbe` 端口，由组合根注入 `CachedProcessProbe`，满足「不向外依赖」 |
| 网关 / 原始 I/O 分离 | 后台线程、缓存、网速差分留在网关；单次平台采样留在同目录的原始 I/O 助手（如 `system_probe`）——刷新策略与 I/O 分家 |
| 组帧不碰磁盘 | `BuildStateFrame` 经 `FirmwareCatalog` 端口取 firmware 字段，消除原 `FrameBuilder` 每帧读盘的隐藏依赖 |
| 序列化与传输分离 | 帧编码（`frame_serializer`）从 TCP 推送里拆出，`push_service` 只管 socket |
| 全删 `__init__.py` | 改用 PEP 420 命名空间包。`__init__.py` 一旦开始 re-export 就变成隐形转发层，让「谁依赖谁」从 import 语句上看不出来，也容易招循环导入；现在目录就是层，import 路径即依赖 |
| 组帧保留旧签名 | `BuildStateFrame` 除 `__call__(FrameData)` 外保留 `tick(now, dt, tools, ...)` 位置参数版（标了 `[[deprecated]]`），现存测试仍走这条路径，新代码一律用 `FrameData` |

### 4.3 测试与依赖方向自检

```bash
cd daemon
python3 -m unittest discover -s tests/unit          # 16 例：entities + use_cases
python3 -m unittest discover -s tests/integration   # 4 例：adapters
```

两条命令要分别跑：包内没有 `__init__.py`，从 `tests` 顶层 discover 递归不进子目录。

依赖方向目前靠**评审 + import 语句人工核查**守，没有自动化脚本。核查方式是看内层文件的
import 白名单，最新一次核查（2026-07-27）0 违规：

| 层 | 允许 import | 实测 |
|---|---|---|
| entities | 仅标准库 + 同层 | `dataclasses` / `collections` + `.tool_status`，无 config、无 time |
| use_cases | 标准库 + entities + 同层 interfaces | `datetime`/`dataclasses`/`typing`/`abc` + `..entities.*` + `.interfaces` |
| adapters | 上述 + config | 各实现均 import `...use_cases.interfaces` 里的端口 |
| frameworks | 全部内层 | 只有这一处同时 import ③ 与 ② |

## 5. 代码骨架

### 5.1 抽象端口（`use_cases/interfaces.py`）

```python
class ToolStatusFeed(ABC):
    @abstractmethod
    def poll(self, now: float) -> List[ToolStatus]: ...

class ToolStatusRegistry(ToolStatusFeed):
    @abstractmethod
    def ingest_statusline(self, payload: dict) -> bool: ...
    @abstractmethod
    def mark_error(self, tool: str, now: float, hold: float) -> bool: ...

class WeatherProvider(ABC):
    @abstractmethod
    def get(self) -> Optional[dict]: ...

class SystemMonitor(ABC):
    @abstractmethod
    def get(self) -> Optional[dict]: ...

class ChatFeed(ABC):
    @abstractmethod
    def get(self, now: float) -> Optional[dict]: ...
    @abstractmethod
    def ingest(self, payload: dict) -> bool: ...

class FirmwareCatalog(ABC):
    @abstractmethod
    def frame_field(self) -> Optional[dict]: ...

class StatePublisher(ABC):
    @abstractmethod
    def broadcast(self, frame: dict) -> None: ...

class FirmwareStore(ABC):
    @abstractmethod
    def publish(self, source=None) -> dict: ...

class ProcessProbe(ABC):
    @abstractmethod
    def is_alive(self, name: str) -> bool: ...

class Clock(ABC):
    @abstractmethod
    def now(self) -> float: ...
    @abstractmethod
    def now_dt(self): ...
    @abstractmethod
    def sleep(self, seconds: float) -> None: ...
```

### 5.2 组帧用例（`use_cases/build_state_frame.py`）

```python
class BuildStateFrame:
    def __init__(self, firmware_catalog: FirmwareCatalog, settings: FrameSettings):
        self._firmware = firmware_catalog
        self._settings = settings                # 昼夜/亮度/电量阈值，注入
        self._banner = BatteryBanner(settings.battery_low, settings.battery_low_clear)

    def __call__(self, data: FrameData) -> dict:
        # 过滤离线工具 → 昼夜亮度 → 页面决策（对话页凌驾）→ 组装帧
        # alert 由 BatteryBanner.evaluate，firmware 由 FirmwareCatalog 注入
        # dt/now 由调用方经 Clock 提供，本用例不读时钟
        return self._assemble(data.now, data.dt, data.tools or [],
                              data.weather, data.system, data.chat)

    def tick(self, now=0.0, dt=None, tools=None, weather=None,
             system=None, chat=None):
        """[[deprecated]] 旧位置参数签名，仅为兼容现存调用点/测试保留。"""
        return self._assemble(now, dt, tools or [], weather, system, chat)
```

### 5.3 主循环用例（`use_cases/run_loop.py`）

```python
class RunDaemonLoop:
    def __init__(self, tools, weather, system, chat,
                 build_frame, publisher, clock, interval): ...

    def tick_once(self) -> dict:
        # 各端口采集（含 clock.now / clock.now_dt）→ FrameData
        #   → BuildStateFrame → StatePublisher.broadcast
        ...

    def run(self):
        while True:
            self.tick_once()
            self._clock.sleep(self._interval)
```

### 5.4 采集器聚合（`adapters/collectors/collector_group.py`）

```python
class CollectorGroup(ToolStatusRegistry):
    def __init__(self, collectors, slots):
        # 同一 tool 重复注册直接 ValueError，避免静默覆盖
        ...

    def poll(self, now: float) -> list:
        # 按 config.TOOL_SLOTS 顺序出结果，缺插件的槽位补 offline 占位
        return [self._poll_slot(tool, now) for tool in self._slots]

    def ingest_statusline(self, payload: dict) -> bool: ...   # 只投递给 claude
    def mark_error(self, tool, now, hold) -> bool: ...        # 按工具路由
```

采集器基类在同目录 `base.py`，只依赖 `ProcessProbe` 端口：

```python
class Collector(ABC):
    tool: str

    def __init__(self, probe: ProcessProbe):
        self.state = CollectorState(tool=self.tool)
        self._probe = probe

    def mark_error(self, now: float, hold: float): ...   # 皱眉保持 hold 秒

    @abstractmethod
    def poll(self, now: float) -> ToolStatus: ...
```

### 5.5 组合根（`frameworks/dependencies.py`）

```python
def make_publish_firmware() -> PublishFirmware:
    """CLI 用：发布固件用例（自带磁盘存储驱动）。"""
    return PublishFirmware(DiskFirmwareStore())


def _frame_settings() -> FrameSettings:
    """从 config 读出组帧阈值注入用例——config 只被最外层碰。"""
    ...


def run():
    # 具体实现（原始 I/O 与系统访问）
    process_list = ProcessList(); firmware_store = DiskFirmwareStore()
    clock = SystemClock()
    # ③ adapters（实现端口）
    probe = CachedProcessProbe(process_list)
    registry = CollectorGroup([ClaudeCollector(probe), CodexCollector(probe),
                               GeminiCollector(probe), GrokCollector(probe)],
                              config.TOOL_SLOTS)
    weather = WeatherGateway(OpenMeteoSource())
    sysmon = SysMonGateway(PlatformSystemProbe())
    chat = ChatService()
    firmware_catalog = DiskFirmwareCatalog(firmware_store)
    push = TcpPushServer(encode=to_line)
    ingest_controller = IngestController(IngestStatusLine(registry),
                                         MarkToolError(registry), IngestChat(chat))
    # ② use_cases（注入端口 + 从 config 读出的 FrameSettings）
    build_frame = BuildStateFrame(firmware_catalog, _frame_settings())
    loop = RunDaemonLoop(registry, weather, sysmon, chat, build_frame, push,
                         clock, interval=config.PUSH_INTERVAL)
    # 接线并启动各服务
    push.start(); start_ingest_server(ingest_controller); start_beacon()
    start_device_server(firmware_store, DeviceReportController().report)
    # 启动日志：打印四个端口 + 已发布固件（catalog.load_manifest，仅外层使用）
    ...
    loop.run()
```

入口薄壳只做命令分发（`__main__.py`）：无参数 `run()`；`publish [路径]` 走
`make_publish_firmware()`，打印版本 / SHA256 / 大小；其他参数直接 `SystemExit`。

## 6. 数据结构

### 6.1 领域实体

**`ToolStatus`** — 摆件总览页一行的内容

| 字段 | 类型 | 说明 |
|---|---|---|
| `tool` | `str` | claude / codex / grok / gemini |
| `status` | `str` | working / idle / offline |
| `model` | `str` | 最近活跃会话的模型名 |
| `context_pct` | `int` | 上下文占用 0-100 |
| `sessions` | `int` | 会话数角标 |
| `mood` | `str` | work / sleep / sweat / error |

**`SessionInfo`** — 单个会话快照

| 字段 | 类型 | 说明 |
|---|---|---|
| `session_id` | `str` | 会话标识 |
| `last_update` | `float` | 最后更新的 Unix 时间 |
| `model` | `str` | 模型名 |
| `context_pct` | `int` | 上下文占用 |

**`CollectorState`** — 采集器会话集合 + 聚合规则

| 成员 | 类型 | 说明 |
|---|---|---|
| `sessions` | `dict` | session_id → SessionInfo |
| `error_until` | `float` | 报错皱眉保持截止时刻 |
| `aggregate(now, working_window, expire, process_alive, sweat_pct)` | 方法 | 清理过期 → 推导状态 → 推导表情；时间与四个阈值全部由外层注入 |

表情优先级（`_derive_mood`）：报错皱眉 > 上下文 ≥ `sweat_pct` 冒汗 > 工作 > 睡眠。

### 6.2 状态帧字段（TCP :8462 每秒一行）

| 字段 | 类型 | 含义 |
|---|---|---|
| `type` | `str` | 恒为 `"state"` |
| `page` | `str` | overview / chat / saver |
| `time` / `date` | `str` | `"14:32"` / `"2026年7月14日 周二"` |
| `date_full` / `time_full` | `str` | 页脚专用 |
| `date_ascii` | `str` | `"07-14 MON"`，仅开机彩蛋在用 |
| `tools` | `list` | 各工具 `ToolStatus.to_dict()`（离线不占行）|
| `weather` / `system` | `dict?` | 天气 / 系统快照 |
| `alert` | `dict?` | 电量横幅（warn/ok），滞回避免闪烁 |
| `chat` | `dict?` | 字幕页数据 |
| `brightness` | `int` | 背光百分比（昼夜）|
| `firmware` | `dict?` | OTA：sha256/size/version/port/path，没发布过为 None |

### 6.3 网络端口

| 端口 | 绑定 | 协议 | 用途 |
|---|---|---|---|
| 8462 | 0.0.0.0 | TCP | 状态帧推送给摆件 |
| 8463 | 0.0.0.0 | HTTP | 本机入站：/statusline、/event、/chat；局域网入站：/audio |
| 8464 | 广播 | UDP | 发现广播 `AICUBE1 tcp=8462` |
| 8465 | 0.0.0.0 | HTTP | OTA 设备口：GET /firmware.bin、POST /device |

## 7. 风险与依赖

| 风险 / 依赖 | 说明 | 处理方式 |
|---|---|---|
| 层次划分被侵蚀 | 后续改动可能让内层反向 import 外层，破坏依赖规则 | 目前只有评审 + import 白名单人工核查（2026-07-27 复核 0 违规，见 4.3）；**尚无自动化脚本，建议后续补一个 import 方向检查加进测试** |
| 端口膨胀 | 每个细节都抽端口会过度设计 | 只有跨层、可替换、需测试隔离的边界才抽端口（现 9 个）；文件系统在采集器内直接用 pathlib |
| 协议帧回归 | 组帧逻辑分散到多文件后字段易漂 | `tests/unit/test_frame.py` 契约测试锁字段集合与关键类型（含 `date_full`/`date_ascii` 这类被固件彩蛋依赖的旧字段）|
| 测试漏跑 | 无 `__init__.py` 时 `discover -s tests` 递归不进子目录，会「0 failures」地假绿 | unit / integration 两条 discover 命令分别跑，见 4.3 |
| 旧签名残留 | `BuildStateFrame.tick` 与 `__call__` 并存，可能长期两套调用路径 | 标注 `[[deprecated]]`；现存测试迁到 `FrameData` 后即可删 |
| 配置耦合 | 阈值散落进内层会让业务规则依赖 config | 内层不 import config；阈值经 `FrameSettings`、时间经 `Clock` 端口由组合根注入 |
| Python 3.9 兼容 | 不能用 `X | Y` 联合类型语法 | 统一用 `typing.Optional` / `Protocol` |
| 平台差异 | CPU/内存/网速/电池/进程列表三平台命令不同 | 差异封在 `adapters/gateways/` 的原始 I/O 里，内层无感知 |
| 组合根单点 | 装配集中在 `frameworks/dependencies.py`，接线错会整体起不来 | 导入即校验（`import frameworks.dependencies` 贯穿各层）；启动打印各端口 |
