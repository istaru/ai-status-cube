# AI 状态摆件 · 采集器（Daemon）

跑在电脑上的常驻程序，收集 Claude Code / Codex / Grok 的会话状态，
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
Grok       ──（占位，未安装）───────────────┘         └──▶ UDP :8464 发现广播
```

- **Claude**：`hooks/claude-statusline-forward.sh` 已挂入 `~/.claude/settings.json`
  的 `statusLine`，每次刷新把 JSON 异步转发给 daemon（daemon 不在也不影响显示）。
- **Codex**：旁路解析 `~/.codex/sessions/**/rollout-*.jsonl`（模型名 + token_count
  事件算上下文百分比），文件 mtime 判定活动。基于 codex-cli 0.144.x 实测格式。
- **Grok**：占位插件，恒显「未运行」，装了 grok CLI 后补实现。

## 显示语义（详见根目录 CONTEXT.md）

- 每工具一行：状态灯（工作中/空闲/未运行）+ 模型名 + 上下文% + 多会话角标
- 多会话取「最近活跃会话」；任一会话工作中即亮绿灯
- 全部空闲超过 5 分钟 → 时钟页（阈值：`config.IDLE_TO_CLOCK`）

## 配置

端口、阈值全部集中在 `aicube_daemon/config.py`。
