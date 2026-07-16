# AI 状态摆件 · 采集器（Daemon）

跑在电脑上的常驻程序，收集 Claude Code / Codex / Grok / Gemini 的会话状态，
通过局域网推送给桌面摆件。macOS / Windows / Linux 通用，**仅依赖 Python 3.9+ 标准库**。

## 运行

```bash
cd daemon
python3 -m aicube_daemon        # 启动采集器
python3 sim_cube.py             # 另开一个终端：模拟摆件（硬件到货前用，终端文字版）
```

用浏览器直接打开 `docs/sim_cube_preview.html` 可以看像素屏效果的可视化预览（不连
daemon，纯静态演示数据）。**改 UI 相关代码时必须同步更新这个文件**，规则见根目录
`CLAUDE.md`。

## 架构

```
Claude Code ──statusLine 钩子──▶ HTTP :8463 ─┐
Codex CLI  ──~/.codex 会话日志解析──────────┤──▶ 聚合 ──▶ TCP :8462 推送 ──▶ 摆件
Grok       ──（占位，未安装）───────────────┤         └──▶ UDP :8464 发现广播
Gemini CLI ──~/.gemini/tmp 活动判定─────────┘
```

### 代码组织

```
aicube_daemon/
  main.py       — 主循环：接线与节拍，每 PUSH_INTERVAL 秒采集 → FrameData → 推送
  frame.py      — 状态帧权威定义：FrameBuilder.__call__(FrameData) 组装帧，
                  FrameData 是 6 个命名域的数据类（now/dt/tools/weather/system/chat）
  models.py     — 领域模型：ToolStatus / SessionInfo / CollectorState.aggregate()（三线程编排）
  config.py     — 全局配置（端口/阈值/路径）
  server.py     — 网络层：TCP 推送 / HTTP 接收 / UDP 发现广播
  procutil.py   — 跨平台进程检测
  chat.py       — 对话字幕服务
  weather.py    — 天气模块（Open-Meteo，无 key）
  sysmon.py     — 系统监控：SysMonService（实例方法采样，无模块级全局状态）
  collectors/
    __init__.py — Collector ABC
    claude.py   — Claude Code 采集器
    codex.py    — Codex CLI 采集器
    gemini.py   — Gemini CLI 采集器（按公开数据布局预实现）
    grok.py     — 占位插件
  __init__.py   — 包入口
  __main__.py   — python3 -m aicube_daemon

tests/
  test_frame.py — 状态帧契约与展示决策的回归防线
```

- **Claude**：`hooks/claude-statusline-forward.sh` 已挂入 `~/.claude/settings.json`
  的 `statusLine`，每次刷新把 JSON 异步转发给 daemon（daemon 不在也不影响显示）。
- **Codex**：旁路解析 `~/.codex/sessions/**/rollout-*.jsonl`（模型名 + token_count
  事件算上下文百分比），文件 mtime 判定活动。基于 codex-cli 0.144.x 实测格式。
- **Grok**：占位插件，恒显「未运行」，装了 grok CLI 后补实现。
- **Gemini**：按 gemini CLI 公开的本地数据布局预实现——`~/.gemini/tmp/<hash>/logs.json`
  的 mtime 判定活动，模型名读 `~/.gemini/settings.json`，上下文百分比暂无本地来源
  （恒 0）。本机尚未安装 gemini CLI，装好后如格式有出入再修。

## 显示语义（详见根目录 CONTEXT.md）

- 总览页按运行中的工具数切田字格（1 整屏 / 2 对切 / 3 田字格留空格 / 4 满格），
  每格：品牌色机器人 + 模型名 + 上下文% + 多会话角标（sim_cube.py 是终端
  字符版，以每工具一行近似；像素效果看 docs/sim_cube_preview.html）
- 多会话取「最近活跃会话」；任一会话工作中即为工作中（格子高亮）
- 机器人表情四档（A8），daemon 推导后随状态推送（`mood` 字段），摆件只渲染：
  报错皱眉（红）> 上下文 ≥80% 冒汗 > 工作轮播 > 空闲闭眼
  （阈值：`config.CTX_SWEAT_PCT` / `config.ERROR_FACE_HOLD`）
- 全部空闲超过 5 分钟 → 时钟页（阈值：`config.IDLE_TO_CLOCK`）
- 对话进行中 → 字幕页凌驾于以上所有页面（A6，静默 `config.CHAT_PAGE_HOLD`
  秒后退回）；每帧附带 `brightness` 背光百分比（A7，`config.NIGHT_START/END`，
  真机映射 BLK 引脚 PWM）
- 夜间 + 空闲 → 屏保页 `page:"saver"` 替代时钟/系统轮换（A10，
  `config.SAVER_AT_NIGHT` 可关）；开机动画（A11）是渲染端本地行为，
  见 `sim_cube.py` 的 `boot_frames()`（节日彩蛋日期表 `BOOT_EGGS`）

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

statusLine 等数据源里没有现成的报错信号，daemon 开了一个通用 HTTP 入口，
任何脚本/钩子检测到某工具报错时 POST 一下即可，机器人皱眉 30 秒：

```bash
curl -s -X POST http://127.0.0.1:8463/event \
  -H 'Content-Type: application/json' \
  -d '{"tool": "claude", "event": "error"}'
```

## 推送协议（状态帧）

TCP :8462 上每秒推一行 JSON（换行分隔）。**权威定义在 `aicube_daemon/frame.py`
的 `FrameBuilder._assemble()`**（全部字段在同一处组装），字段形状由
`tests/test_frame.py` 的契约测试锁定。入口是 `builder(FrameData(...))` 或向后
兼容的 `builder.tick(...)`。速查：

| 字段 | 类型 | 含义 |
|---|---|---|
| `type` | str | 恒为 `"state"` |
| `page` | str | `overview` / `clock` / `system` / `chat` / `saver` |
| `time` / `date` | str | `"14:32"` / `"2026年7月14日 周二"` |
| `date_ascii` | str | ASCII 日期 `"07-14 MON"`（固件无中文字库时的备选） |
| `tools` | list | 运行中的工具，每项 `{id, status, model, context_pct, sessions, mood}` |
| `weather` | dict\|null | `{city, desc, temp, tmax, tmin}`；null = 尚未获取 |
| `system` | dict\|null | `{cpu, mem, down_kbps, up_kbps, battery}` |
| `alert` | dict\|null | 电量横幅 `{level: warn\|ok, text}` |
| `chat` | dict\|null | 字幕页数据 `{state, lines}`；null = 无对话 |
| `brightness` | int | 背光 %（真机映射 BLK PWM） |

## 测试

```bash
cd daemon
python3 -m unittest discover -s tests   # 状态帧契约与展示决策的回归防线
```

## 配置

跨模块共用的端口、阈值集中在 `aicube_daemon/config.py`。个别采集器/后台线程
的私有节拍常量就近定义在自己的模块里，未收编：`collectors/codex.py` 与
`collectors/gemini.py` 的 `_SCAN_INTERVAL`（目录扫描间隔）、`gemini.py` 的
`_SETTINGS_TTL`（模型名缓存有效期）、`sysmon.py` 的 `REFRESH`（系统信息采样间隔）。
