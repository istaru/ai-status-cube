# AI 状态摆件 · 采集器（Daemon）

跑在电脑上的常驻程序，收集 Claude Code / Codex / Grok / Gemini 的会话状态，
通过局域网推送给桌面摆件。macOS / Windows / Linux 通用，**仅依赖 Python 3.9+ 标准库**。

> **职责边界**：daemon **只负责数据源的收集与发送**，不做渲染、不看效果。
> 页面排版与交互的事实来源是 `web/cube_preview.html`，效果验收只在真机固件
> （`firmware/`）上看。详见根目录 `CONTEXT.md`。

## 目录结构

| 目录 | 作用 |
|------|------|
| `aicube_daemon/` | Python 包主体，按 Clean Architecture 分四层（entities / use_cases / adapters / frameworks），详见下文「代码组织」 |
| `tests/` | 测试：`unit/` 只测内层纯逻辑，`integration/` 测 adapters 层；跑法见下文「测试」 |
| `wake_word/` | 「你好佑伊」唤醒模型资产（`nihaoyouyi.json` 元数据 + `stream_state_internal_quant.tflite`）；固件构建时由 `firmware/tools/fetch_wake_model.py` 校验 SHA256 并嵌入 |
| `dist/` | OTA 已发布固件，`publish` 命令生成（gitignore，不入库） |
| `var/` | 运行时产物，如摆件 `/audio` 上传的 WAV 落在 `var/audio/`（gitignore，不入库） |

## 运行

```bash
cd daemon
python3 -m aicube_daemon        # 启动采集器
```

想确认推出去的帧对不对，直接看 TCP :8462 的原始 JSON：

```bash
nc 127.0.0.1 8462
```

## 架构

```
Claude Code ──~/.claude/projects 会话日志解析──┐
摆件 PCM 录音 ──/audio──▶ WAV/本地 ASR──▶ 固定意图 ──┐
状态采集 ────────────────────────────────────────┼──▶ TCP :8462 推送 ──▶ 摆件
                                               └──▶ 喇叭测试一次性指令
Codex CLI  ──~/.codex 会话日志解析──────────┤         └──▶ UDP :8464 发现广播
Grok       ──（占位，未安装）───────────────┤
Gemini CLI ──~/.gemini/tmp 活动判定─────────┘
```

### 代码组织（Clean Architecture 分层）

依赖规则：源代码依赖只能从外向内。内层不认识外层，跨层调用一律走
`use_cases/interfaces.py` 里的抽象接口，具体实现由 `frameworks/dependencies.py`
（组合根）注入。

```
aicube_daemon/
  config.py        — 全局配置（端口/阈值/路径）；只被 adapters/frameworks 读取，
                     内层(entities/use_cases)不 import，阈值经 FrameSettings 等注入
  main.py / __main__.py — 入口薄壳（python3 -m aicube_daemon [publish]）

  entities/        ① 企业业务规则（纯逻辑，零 I/O、零时钟、不 import config）
    tool_status.py      — ToolStatus / SessionInfo
    collector_state.py  — CollectorState.aggregate()：清理过期→推导状态→表情
    display_rules.py    — brightness_for / pick_page / BatteryBanner（横幅滞回）
    chat_log.py         — 字幕聚合状态机（无锁、无时钟）
    firmware_release.py — 「算不算发布过」「帧字段长什么样」的规则
    audio.py            — PCM 格式与时长边界
    voice_intent.py     — 固定语音意图匹配

  use_cases/       ② 业务用例 + 接口定义（只依赖 entities + interfaces）
    interfaces.py       — 抽象接口（端口）＝依赖倒置边界
    build_state_frame.py— 组一帧（firmware 字段/阈值经端口与 FrameSettings 注入）
    run_loop.py         — 主循环节拍：采集→组帧→推送
    ingest.py           — 接收报错 / 字幕 / 音频三条入站
    publish_firmware.py — 发布固件

  adapters/        ③ 接口适配器（格式转换 + 具体实现，实现 interfaces）
    controllers/        — 入站 HTTP：ingest/device 控制器 + HTTP 服务器
    repositories/       — 数据源与固件持久化：firmware_catalog / firmware_store
    collectors/         — 各工具采集器 + collector_group（数据源）
    gateways/           — 外部/系统网关：weather / sysmon / process / clock（网关 + 原始 I/O 同处）
    services/           — 其他服务：push_service / beacon_service / chat_service /
                         audio_service / asr_service / speaker_test_service /
                         frame_serializer

  frameworks/      ④ 框架配置与应用组装
    dependencies.py     — 依赖注入工厂（组合根）：唯一装配 ③→② 并运行的地方

tests/
  unit/            — 只测 entities 与 use_cases（test_frame.py）
  integration/     — 测 adapters 层（test_collector_group.py）
```

> 注：截图式标准布局里 `adapters/` 还常有 `models.py`（ORM）；本项目不落数据库，
> 故省略。`repositories/` 在这里承载固件产物的读写（最贴近 Repository 语义）。

- **Claude**：旁路解析 `~/.claude/projects/<项目>/*.jsonl`（模型名取 assistant
  事件，文件 mtime 判定活动）。Claude 日志没有可靠的上下文窗口分母，当前上下文百分比为 0。
- **Codex**：旁路解析 `~/.codex/sessions/**/rollout-*.jsonl`（模型名 + token_count
  事件算上下文百分比），文件 mtime 判定活动。基于 codex-cli 0.144.x 实测格式。
- **Grok**：占位插件，恒显「未运行」，装了 grok CLI 后补实现。
- **Gemini**：按 gemini CLI 公开的本地数据布局预实现——`~/.gemini/tmp/<hash>/logs.json`
  的 mtime 判定活动，模型名读 `~/.gemini/settings.json`，上下文百分比暂无本地来源
  （恒 0）。本机尚未安装 gemini CLI，装好后如格式有出入再修。

## 显示语义（详见根目录 CONTEXT.md）

- 总览页按运行中的工具数切田字格（1 整屏 / 2 对切 / 3 田字格留空格 / 4 满格），
  每格：品牌色机器人 + 模型名 + 上下文% + 多会话角标（排版基准看
  web/cube_preview.html，效果看真机固件）
- 多会话取「最近活跃会话」；任一会话工作中即为工作中（格子高亮）
- 机器人表情四档（A8），daemon 推导后随状态推送（`mood` 字段），摆件只渲染：
  报错皱眉（红）> 上下文 ≥80% 冒汗 > 工作轮播 > 空闲闭眼；冒汗进入阈值为
  `config.CTX_SWEAT_PCT`，回落到 `config.CTX_SWEAT_CLEAR_PCT` 或以下才解除，
  避免动画在阈值附近反复重播（报错保持时长为 `config.ERROR_FACE_HOLD`）。
- 至少一个 AI 工具正在运行（工作或空闲）→ 总览页
- 对话进行中 → 字幕页凌驾于以上所有页面（A6，静默 `config.CHAT_PAGE_HOLD`
  秒后退回）；每帧附带 `brightness` 背光百分比（A7，`config.NIGHT_START/END`，
  真机映射 BLK 引脚 PWM）
- 没有 AI 工具且没有对话 → 屏保页 `page:"saver"`；昼夜只决定背光；
  开机动画（A11）是渲染端本地行为，
  由固件自己放，daemon 不参与

## 对话字幕打点（A6 字幕页）

语音链路（PLAN-VOICE 阶段四）或任何脚本把 ASR 文本 / AI 回复 POST 过来，
摆件立即切到字幕页滚动显示，静默 10 秒自动退回：

```bash
# state：listening 聆听 / thinking 思考 / speaking 回答（可单发，只换表情）
curl -s -X POST http://127.0.0.1:8463/chat \
  -H 'Content-Type: application/json' \
  -d '{"state": "speaking", "role": "assistant", "text": "深圳多云，现在 31 度。"}'
# 用户侧字幕：role 填 user
curl -s -X POST http://127.0.0.1:8463/chat \
  -H 'Content-Type: application/json' \
  -d '{"role": "user", "text": "今天天气怎么样？"}'
```

## 报错事件打点（A8 皱眉表情）

各工具状态日志里没有现成的报错信号，daemon 开了一个通用 HTTP 入口，
任何脚本/钩子检测到某工具报错时 POST 一下即可，机器人皱眉 30 秒：

```bash
curl -s -X POST http://127.0.0.1:8463/event \
  -H 'Content-Type: application/json' \
  -d '{"tool": "claude", "event": "error"}'
```

## 语音 PCM 上行（V2' 第一条垂直切片）

daemon 已实现 `POST /audio`，端口仍是 `:8463`，监听局域网地址供摆件上传；
`/event`、`/chat` 仍只接受本机请求。请求体是原始
PCM，可用 `Content-Length` 或 HTTP chunked 传输，必须带以下请求头：

```text
Content-Type: audio/pcm
X-Audio-Sample-Rate: 16000
X-Audio-Channels: 1
X-Audio-Sample-Width: 2
```

每次最多 8 秒（256000 字节）。daemon 会把 PCM 封装成 16kHz/16bit/单声道 WAV，
保存到 `daemon/var/audio/`，并返回音频 ID、字节数和时长；该目录已被 gitignore。
保存成功后由本地 whisper.cpp 识别，第一版只匹配“播放音乐”。匹配成功时，状态帧
会在 `speaker_test` 字段带一个带 ID 的一次性指令，固件收到相同 ID 只播放一次。

首次启用本地 ASR：

```bash
brew install whisper-cpp
mkdir -p daemon/models
curl -L https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base-q5_1.bin \
  -o daemon/models/ggml-base-q5_1.bin
```

没有模型或 `whisper-cli` 时，PCM 仍会保存，但不会触发喇叭测试。

本地用一小段 PCM 验证接口：

```bash
python3 - <<'PY'
import urllib.request

pcm = b"\0\0" * 1600
request = urllib.request.Request("http://127.0.0.1:8463/audio", data=pcm, method="POST")
request.add_header("Content-Type", "audio/pcm")
request.add_header("X-Audio-Sample-Rate", "16000")
request.add_header("X-Audio-Channels", "1")
request.add_header("X-Audio-Sample-Width", "2")
print(urllib.request.urlopen(request).read().decode())
PY
```

## 推送协议（状态帧）

TCP :8462 上每秒推一行 JSON（换行分隔）。**权威定义在
`aicube_daemon/use_cases/build_state_frame.py` 的 `BuildStateFrame._assemble()`**
（全部字段在同一处组装），字段形状由 `tests/test_frame.py` 的契约测试锁定。
入口是 `build_frame(FrameData(...))` 或向后兼容的 `build_frame.tick(...)`。速查：

| 字段 | 类型 | 含义 |
|---|---|---|
| `type` | str | 恒为 `"state"` |
| `page` | str | `overview` / `chat` / `saver` |
| `time` / `date` | str | `"14:32"` / `"2026年7月14日 周二"` |
| `date_ascii` | str | ASCII 日期 `"07-14 MON"`；**只剩开机节日彩蛋在用**（固件按开头 `MM-DD` 解析月日），改格式会让彩蛋静默失效 |
| `date_full` / `time_full` | str | 页脚专用 `"2026-07-14 周二"` / `"00:41:23"`；总览/对话两页的共用页脚拼成 `2026-07-14 周二 · 00:41:23` |
| `tools` | list | 运行中的工具，每项 `{id, status, model, context_pct, sessions, mood}` |
| `weather` | dict\|null | `{city, desc, temp, tmax, tmin}`；null = 尚未获取 |
| `system` | dict\|null | `{cpu, mem, down_kbps, up_kbps, battery}`；固件的右上角状态栏只用前四项，`battery` 只喂 `alert` 横幅（台式机为 null，不影响状态栏显示） |
| `alert` | dict\|null | 电量横幅 `{level: warn\|ok, text}` |
| `chat` | dict\|null | 字幕页数据 `{state, lines}`；null = 无对话 |
| `speaker_test` | dict\|null | 喇叭测试指令 `{id, clip}`；null = 没有待播放指令，固件按 ID 去重 |
| `brightness` | int | 背光 %（真机映射 BLK PWM） |
| `firmware` | dict\|null | OTA 已发布固件 `{sha256, size, version, port, path}`；null = 没发布过，摆件跳过。**判定升不升级只看 `sha256`**（内容寻址），`version` 仅供显示。不带完整 URL——摆件用它连着的 daemon IP 自己拼，daemon 猜自己的局域网 IP 在多网卡机器上会猜错 |

## OTA 在线升级

决策与理由见 `docs/adr/0005-OTA在线升级.md`。发布是**显式动作**，编译产物待在
`.pio` 里不算数：

```bash
cd firmware && ~/.venvs/platformio/bin/pio run   # 先编译
cd ../daemon && python3 -m aicube_daemon publish  # 再发布（零参数）
```

`publish` 把产物拷进 `daemon/dist/`、算 SHA256、写 `manifest.json`。采集器在跑的话，
摆件下一帧就会看到并自动升级。

设备口 **:8465**（绑 `0.0.0.0`，摆件要够得着）提供两个端点：

| 端点 | 用途 |
|---|---|
| `GET /firmware.bin` | 摆件下载固件 |
| `POST /device` | 摆件开机上报 `{version, sha256, just_upgraded, rolled_back, blacklisted}` |

上报这条是必需的：状态帧那条 TCP 是**单向**的（daemon → 摆件），没有它就无法
知道升级到底成没成、还是悄悄回滚了。采集器终端会直接打印结果。

`HTTP_INGEST_PORT`（:8463）同时承载本机打点和摆件 `/audio`。服务监听局域网以便摆件
上传，但 `/event`、`/chat` 会拒绝非本机来源；音频接口是唯一的局域网
入口。OTA 仍使用独立的 `:8465`。

## 测试

包内无 `__init__.py`（Python 3.9+ 隐式命名空间包），`unittest discover` 从 `tests`
往下递归子目录时找不到测试——分别指向 `unit/` 与 `integration/` 两条命令跑：

```bash
cd daemon
python3 -m unittest discover -s tests/unit          # 状态帧契约与展示决策的回归防线
python3 -m unittest discover -s tests/integration    # 采集器组的轮询与事件路由
```

## 配置

跨模块共用的端口、阈值集中在 `aicube_daemon/config.py`。个别采集器/后台线程
的私有节拍常量就近定义在自己的模块里，未收编：`collectors/codex.py` 与
`collectors/gemini.py` 的 `_SCAN_INTERVAL`（目录扫描间隔）、`gemini.py` 的
`_SETTINGS_TTL`（模型名缓存有效期）、`sysmon.py` 的 `REFRESH`（系统信息采样间隔）。
