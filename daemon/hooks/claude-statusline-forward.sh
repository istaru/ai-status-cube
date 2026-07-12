#!/bin/bash
# Claude Code statusLine 转发包装：
#   1. 把 statusLine JSON 异步 POST 给采集器（daemon 没启动时静默失败，不影响显示）
#   2. 原样交给用户原有的 statusline 脚本渲染，显示效果零改动
# 安装方式：把 ~/.claude/settings.json 的 statusLine.command 指到本脚本。

input=$(cat)

printf '%s' "$input" | curl -s --max-time 0.3 \
  -X POST -H 'Content-Type: application/json' --data-binary @- \
  http://127.0.0.1:8463/statusline >/dev/null 2>&1 &

printf '%s' "$input" | bash ~/.claude/statusline-command.sh
