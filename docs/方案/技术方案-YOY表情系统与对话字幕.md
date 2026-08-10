# 技术方案-YOY表情系统与对话字幕

> 覆盖需求：A8 表情系统扩展（YOY 字母脸 + 状态动画）、A6 对话字幕页。
> 状态：已实现（采集器数据侧 + 预览页排版侧 + 真机固件均已落地）。

## 1. 需求概述

### 1.1 做什么

**A8 表情系统**：把总览页每格里的角色从「品牌色小机器人」升级为 **YOY 字母脸**——
用 Press Start 2P 像素字体写的三个字符，按工具状态换字形并配专属动画。字母脸既是
产品名 YOY 的具象化，也是状态的一眼可读表达。

**A6 对话字幕页**：语音链路（或任何脚本）POST 一条字幕即切入的独立页面，凌驾于
常规页面之上：佑伊三态表情 + 最近几条对话滚动字幕 + 共用页脚，静默 10 秒退回。

### 1.2 表情档位与字形

| 优先级 | 情绪 | 字形 | 触发条件 | 动画 |
|---|---|---|---|---|
| 1（最高） | 报错 | `YxY` | 收到 `/event` 报错打点，保持 30 秒 | 硬切闪烁 |
| 2 | 冒汗 | `Y0Y` | 上下文 ≥80%（与进度条变红同阈值） | 抖动 + 汗珠滴落 |
| 3 | 工作 | `YOY` ⇄ `YoY` | 该工具任一会话工作中 | 呼吸 + 轻摆，字母帧 550ms 轮播 |
| 4 | 空闲 | `yoy` | 工具在运行但无活动 | 打盹 + 右上角飘 `z`（多张脸错开 300ms） |

对话页另有一组三态：**聆听 / 思考（摇头 + 转问号）/ 回答**。

### 1.3 范围边界

- **做**：表情推导（采集器）、字母脸组件与动画（固件）、字幕页渲染、字幕/报错两个
  HTTP 打点入口。
- **不做**：语音链路本身（B1-B5，计划内，见 `docs/产品/开发计划-语音.md`）——字幕页
  只提供渲染端，语音接上即用；对话逻辑与大模型调用不在摆件上。
- 动画参数逐条对应 `web/cube_preview.html` 的 `@keyframes`，两边不允许分叉。

### 1.4 一条关键设计

**字母帧由渲染端自走，不跟采集器推送节拍。** 早期字母轮播跟着每秒一帧走，
节奏被网络抖动带歪。现在由固件内部 550ms `lv_timer` 推进（与预览页
`setInterval(tickAnimation, 550)` 同节拍），采集器只推「什么情绪」，不推「第几帧」。

## 2. 流程

### 2.1 表情推导（采集器侧，每帧）

```mermaid
flowchart TD
  A[取某工具的聚合状态] --> B{30 秒内收到过 error 事件}
  B -->|是| C[mood = error, 字形 YxY]
  B -->|否| D{context_pct >= 80}
  D -->|是| E[mood = sweat, 字形 Y0Y]
  D -->|否| F{任一会话在 10 秒工作窗口内有更新}
  F -->|是| G[mood = work, 字形 YOY 与 YoY 轮播]
  F -->|否| H[mood = idle, 字形 yoy 打盹]
  C --> I[随 tools 数组下发 mood 字段]
  E --> I
  G --> I
  H --> I
```

### 2.2 报错事件打点

```mermaid
flowchart TD
  A[任意脚本或钩子检测到工具报错] --> B[POST 127.0.0.1:8463 /event]
  B --> C[collector_group 按 tool 字段路由给对应插件]
  C --> D[插件记录报错时刻]
  D --> E{now - 报错时刻 < 30 秒}
  E -->|是| F[该工具 mood 恒为 error]
  E -->|否| G[回落到正常推导链]
```

### 2.3 对话字幕页

```mermaid
flowchart TD
  A[语音链路或脚本 POST /chat] --> B{state 合法 或 text 非空}
  B -->|否| C[返回未接受, 丢弃]
  B -->|是| D[更新 state, text 截断 200 字后入队]
  D --> E[deque 只保留最近 6 条]
  E --> F[刷新 last_event 时间戳]
  F --> G[下一帧 ChatService.get 返回字幕数据]
  G --> H[FrameBuilder 把 page 覆写为 chat]
  H --> I[固件切对话页: 三态表情 + 滚动字幕 + 页脚]
  I --> J{静默超过 10 秒}
  J -->|是| K[get 返回 None, page 回落到 overview 或 saver]
  J -->|否| I
```

## 3. 架构设计

```mermaid
flowchart TD
  A[statusline 钩子 与 会话日志] --> B[各 Collector 插件]
  C[POST /event 报错打点] --> D[CollectorGroup 路由]
  D --> B
  B --> E[CollectorState.aggregate 聚合]
  E --> F[FrameBuilder 组装 tools 含 mood]
  G[POST /chat 字幕打点] --> H[ChatService]
  H --> F
  F --> I[状态帧 TCP 8462]
  I --> J[state_frame_consumer 校验]
  J --> K[page_overview 每格调 faceUpdate]
  J --> L[page_chat 三态表情 + 字幕]
  M[内部 550ms lv_timer] --> K
```

设计要点：

1. **采集器推导情绪，摆件只渲染。** 情绪是叠加在状态之上的展示层推导值，
   与「工作中/空闲/未运行」这个状态本身分开。
2. **报错信号靠通用 HTTP 入口补齐。** statusLine 等数据源里没有现成的报错信号，
   开一个 `/event` 通用入口，任何脚本/钩子都能打点，不必为每个工具单独适配。
3. **摆件上没有输入**，对话页只有单向渲染——不叫「聊天窗口」。

## 4. 模块设计

| 模块 | 文件 | 职责 |
|---|---|---|
| 字母脸组件 | `firmware/src/components/face.h/.cpp` | `faceCreate` / `faceUpdate`，像素字体 + 四组 `lv_anim` + 内部 550ms 定时器 |
| 对话页 | `firmware/src/pages/page_chat.h/.cpp` | 三态表情 + 最近对话滚动 + 共用页脚 |
| 对话字幕服务 | `daemon/aicube_daemon/adapters/services/chat_service.py` | `ChatService.ingest/get`，线程安全，静默超时判定 |
| 采集器插件组 | `daemon/aicube_daemon/adapters/collectors/collector_group.py` | 按工具槽位轮询，把工具状态与报错事件路由给正确插件 |
| HTTP 接收 | `daemon/aicube_daemon/adapters/controllers/ingest_server.py` | `:8463` 监听局域网；`/chat` 与 `/event` 仍校验本机来源，另收 `/audio` |

## 5. 代码骨架

```python
# daemon/aicube_daemon/adapters/services/chat_service.py
CHAT_STATES = ("listening", "thinking", "speaking")   # 聆听 / 思考 / 回答

class ChatService:
    def ingest(self, payload: dict) -> bool:
        """一条字幕事件：{"state", "role": user|assistant, "text"}；
        state 与 text 至少要有一个，返回是否接受"""

    def get(self, now: float):
        """对话进行中返回字幕页数据，静默超时返回 None（= 不占用页面）"""
```

```cpp
// firmware/src/components/face.h
enum class Mood { Work, Idle, Sweat, Error };

lv_obj_t *faceCreate(lv_obj_t *parent, int scale);
void faceUpdate(lv_obj_t *face, Mood mood);   // 只换情绪，字母帧由内部定时器自走

// firmware/src/pages/page_chat.h
void chatPageCreate(lv_obj_t *parent);
void chatPageUpdate(const ChatFrame &frame);
```

## 6. 数据结构

### 6.1 打点接口

```bash
# 字幕：state 可单发（只换表情），role 缺省视为 assistant
curl -s -X POST http://127.0.0.1:8463/chat \
  -H 'Content-Type: application/json' \
  -d '{"state": "speaking", "role": "assistant", "text": "深圳多云，现在 31 度。"}'

# 报错：让该工具皱眉 30 秒
curl -s -X POST http://127.0.0.1:8463/event \
  -H 'Content-Type: application/json' \
  -d '{"tool": "claude", "event": "error"}'
```

### 6.2 状态帧字段

| 字段 | 类型 | 说明 |
|---|---|---|
| `tools[].mood` | str | `error` / `sweat` / `work` / `idle` |
| `chat` | dict \| null | `{state, lines}`；null = 无对话，页面不被占用 |
| `chat.lines[]` | list | 每项 `{role: user\|assistant, text}`，最多 6 条，单条截断 200 字 |

### 6.3 固件侧域类型

```cpp
struct ChatLineFrame { bool fromUser = false; TextView text; };
enum class ChatState { Listening, Thinking, Speaking };
struct ChatFrame {
  ChatState state = ChatState::Listening;
  ChatLineFrame lines[6];
  size_t lineCount = 0;
};
```

### 6.4 关键常量

| 常量 | 值 | 位置 | 含义 |
|---|---|---|---|
| `CTX_SWEAT_PCT` | 80 | `config.py` | 冒汗进入阈值（与进度条变红同阈值） |
| `CTX_SWEAT_CLEAR_PCT` | 75 | `config.py` | 已冒汗时的解除阈值，降到此值或以下才恢复，避免表情动画在阈值附近反复重播 |
| `ERROR_FACE_HOLD` | 30.0 | `config.py` | 报错表情保持秒数 |
| `CHAT_PAGE_HOLD` | 10.0 | `config.py` | 字幕静默多久退出字幕页 |
| `CHAT_MAX_LINES` | 6 | `config.py` | 字幕页保留的最近条数 |
| `WORKING_WINDOW` | 10.0 | `config.py` | 最近 N 秒有更新 → 判定工作中 |
| 字母帧节拍 | 550ms | `face.cpp` | 与预览页 `setInterval` 同值 |
| 睡眠脸错峰 | 300ms | `face.cpp` | 多张脸打盹不同步 |

## 7. 风险与依赖

| 项 | 说明 | 现有对策 |
|---|---|---|
| 动画与预览页分叉 | 两边各调各的，视觉基准失效 | 动画参数逐条对应预览页 `@keyframes`；改一边必须回写另一边 |
| 字母帧被网络抖动带歪 | 早期跟采集器推送节拍走 | 改为固件内部 550ms 定时器自走，采集器只推情绪 |
| 多张脸动画同步显得僵硬 | 4 格同时打盹像复制粘贴 | 睡眠动画按格错开 300ms |
| 报错信号无通用来源 | 状态日志不含报错 | 开放 `/event` 通用打点入口，任何钩子可上报 |
| 字幕入口暴露风险 | `:8463` 监听 0.0.0.0 后被局域网写字幕 | `/chat`、`/event` 按来源地址拒绝非本机请求；仅 `/audio` 允许局域网上传（OTA 设备口仍为 `:8465`） |
| 语音链路尚未接入 | B1-B5 计划内 | 字幕页与打点接口已就绪，语音接上即用，无需再改渲染端 |

依赖：Press Start 2P 像素字体（已嵌入固件）；LVGL `lv_anim`；语音链路（阶段四）为可选上游。

## 9. 验收标准

1. 工具工作中 → 该格 `YOY`/`YoY` 每 550ms 轮播，带呼吸与轻摆。
2. 上下文升到 80% → 字形切 `Y0Y`，开始抖动挂汗珠，同格 LED 上下文条同时变红；之后降到 75% 或以下才退出冒汗，避免上下文读数在 80% 附近波动时反复重启抖动动画。
3. `POST /event` 报错 → 该格立刻 `YxY` 硬切闪烁并**保持 30 秒**，期间即使
   上下文 ≥80% 也不被冒汗顶掉（报错优先级最高）；30 秒后回落。
4. 工具在运行但空闲 → `yoy` 打盹并飘 `z`；4 格同时空闲时动画**不整齐划一**。
5. `POST /chat` 一条 → 摆件立即切对话页；连发 7 条 → 只显示最近 6 条。
6. 只发 `{"state": "thinking"}` 不带 text → 表情切思考态（摇头 + 转问号），字幕不变。
7. 停止打点 10 秒 → 自动退回总览页或屏保页。
8. 对话页与总览页的页脚样式一致（同一实现）。
9. 真机动画与 `web/cube_preview.html` 对照观感一致——**效果以真机为准**。
