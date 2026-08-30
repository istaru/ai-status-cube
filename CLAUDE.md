# 项目开发约定

本文件只写「改哪、怎么改、改完跑什么」。产品概念、术语定义与统一用词在 `CONTEXT.md`，
架构取舍的原因在 `docs/adr/`。写文档前先按这条分工判断内容归属，不要顺手放错地方。

## 目录职责（最高约定，先看这条）

| 目录 | 职责 | 边界 |
|---|---|---|
| `firmware_idf/` | 原生 ESP-IDF 主固件，**当前真机跑的就是它** | 唯一的效果验收口径 |
| `firmware/` | 原 Arduino/pioarduino 固件，迁移期保持可编译可回刷 | 两条构建互不污染 |
| `daemon/` | 电脑端采集器：采集数据、组帧、推送 | **只改数据，不改「长什么样」**，不做渲染不做预览 |
| `web/` | 页面排版与交互的事实来源（设计稿） | 是设计稿，不是验收口径 |
| `docs/` | 产品/方案/ADR/硬件/调研/agent 约定 | 导航见 `docs/README.md` |
| `poc/` | 一次性验证工程，验证完即归档或删除 | 不被主固件依赖 |

数据流：`daemon` 出数据 → `web/cube_preview.html` 定排版 → `firmware_idf` 出效果。
「这样改好不好看 / 动画对不对 / 验收通过没有」一律以真机跑出来的画面为准，不存在第二个口径。

在项目根目录下创建一级子目录时，必须同时在该目录内创建 `README.md` 说明用途，不留无说明的空目录。

## 修改入口索引（哪个需求先看哪个文件）

| 要改的东西 | 先看 |
|---|---|
| 页面排版 / 配色 / 文案 / 交互节拍 | `web/cube_preview.html` → `firmware_idf/main/pages/`、`main/components/` |
| 配网网页 | `web/portal_preview.html` → `firmware_idf/main/portal_page.h`（见下方红线） |
| 状态帧字段、页面决策、亮度、横幅滞回 | `daemon/aicube_daemon/use_cases/build_state_frame.py`、`entities/display_rules.py` |
| 新增/修改某个工具的数据接入 | `daemon/aicube_daemon/adapters/collectors/` |
| 摆件侧收帧、校验、分发 | `firmware_idf/main/state_frame_consumer.*`、`state_frame_render_adapter.*` |
| 页面优先级排序 | `firmware_idf/main/pages/page_arbiter.cpp`（纯函数，有主机端测试） |
| 按钮时序、临时浏览、超时 | `firmware_idf/main/temporary_browsing.cpp` |
| WiFi 连接、发现采集器、配网 | `firmware_idf/main/network/` |
| 唤醒词判定与门控 | `firmware_idf/main/voice/voice_wake_model.*`、`voice_wake_gate.*`；模型资产在 `daemon/wake_word/` |
| 录音上行、提示音、诊断音 | `firmware_idf/main/voice/voice_audio.cpp` |
| 端侧语音播报 | `firmware_idf/main/voice/tts/`、`voice/chat_tts_trigger.*` |
| OTA 下载/回滚/黑名单与升级页 | `firmware_idf/main/ota.cpp`、`main/pages/page_ota.*`；发布侧在 `daemon` |
| 分区表、IDF 构建配置 | `firmware_idf/partitions.csv`、`sdkconfig.defaults` |
| 引脚分配 | `docs/硬件/硬件方案.md`「GPIO 引脚分配」为准 |

## 红线与不可变契约

1. **不可变契约**：对外端口与协议（状态帧 TCP 8462、发现 UDP 8464、录音上行 8463、OTA 8465）、
   硬件接线与引脚、唤醒词模型、NVS 命名空间在迁移中一律不改。改任何一条都要求 daemon 与固件同步
   升级，或让用户已配的 WiFi 丢失。
2. **内部代号 `aicube` 不改**：发现魔数、Python 包名、NVS 命名空间沿用它，纯内部标识改了没收益。
3. **不刷机**：不执行任何 upload/flash 动作，编译验证到构建成功为止；刷机由用户自己做。
4. **生成文件不手改**：两侧的 `portal_page.h` 都由 `web/portal_preview.html` 编译期生成、都已 gitignore——
   `firmware/src/portal_page.h` 走 `firmware/tools/gen_portal_page.py`（platformio.ini 的 `extra_scripts`），
   `firmware_idf` 走 `firmware_idf/tools/gen_portal_page.py`（`main/CMakeLists.txt` 调用，产物落在
   `build/esp-idf/main/generated/`）。改配网页只改预览页，两条构建各自重新生成，不存在手动同步。
5. **编译不等于发布**：编译产物对摆件不可见，必须显式跑一次发布命令，见下方验证一节。
6. **daemon 分层不许简化**：Clean Architecture 四层（entities / use_cases / adapters / frameworks），
   依赖只由外向内，跨层走接口，组合根注入。这是刻意的严格档，不是过度设计。

## 开发流程

- **UI 预览同步（每次都要做）**：涉及排版、配色、文案、交互的改动，**必须先改 `web/cube_preview.html`**，
  再让固件照着它同步，以它为像素级基准；反过来，先在固件试出来的效果定稿后要回写进预览页，两边不能分叉。
  屏幕尺寸/分辨率改动要同步换算预览页的容器尺寸。
- **验证环境**：一切验证（编译、烧录、跑测试）只在 macOS 上做；Windows 环境只写代码改文档，不跑构建和测试。
- **议题跟踪**：议题与规格以本地 Markdown 放在 `.scratch/` 下，见 `docs/agents/议题跟踪器.md`。
- **分流标签**：五个规范分流角色使用默认同名标签，见 `docs/agents/分流标签.md`。
- **陷入死局**：同一问题多次未解决时停止盲改，先加带关键变量、执行路径和时间戳的日志定位根因。

## Git 约定

- 远程为 `origin`（https://github.com/istaru/ai-status-cube.git）。回答仓库配置相关问题前必须先用
  `git remote -v` 实际确认，不要凭印象断言（曾错误声称「没有配置远程」）。
- 本机没有 `gh` CLI，GitHub 操作用 git 命令完成。

## 验证与验收命令

```bash
# 采集器（在 daemon/ 下）
python3 -m unittest discover -s tests/unit          # 状态帧契约与展示决策
python3 -m unittest discover -s tests/integration   # 插件组轮询与事件路由
python3 -m aicube_daemon                            # 启动采集器
python3 -m aicube_daemon publish                    # 发布固件供摆件升级
nc 127.0.0.1 8462                                   # 看推出去的原始状态帧

# IDF 主固件（在 firmware_idf/ 下）
idf.py build

# Arduino 固件（在 firmware/ 下，只验证不上传）
./.venv-pioarduino/bin/pio run -e aicube

# 主机端单元测试（在仓库根，实测可用）
g++ -std=c++17 -I firmware/src firmware/test/test_page_arbiter.cpp \
    firmware/src/pages/page_arbiter.cpp -o /tmp/t && /tmp/t
g++ -std=c++17 -I firmware_idf/main firmware_idf/main/voice/test/test_chat_tts_trigger.cpp \
    firmware_idf/main/voice/chat_tts_trigger.cpp -o /tmp/t && /tmp/t
cc -std=c11 -I firmware_idf/main/voice/tts firmware_idf/main/voice/tts/test/test_playback_session.c \
    firmware_idf/main/voice/tts/playback_session.c -o /tmp/t && /tmp/t
```

`firmware/test/` 的 7 个测试对两侧源码分别编译（`-I firmware/src` 与 `-I firmware_idf/main`）都应通过，
这是迁移等价性的防线；`test_state_frame_consumer` 需额外 `-I` 指向 ArduinoJson 的 `src`。
测试文件不进固件的构建源文件列表，不影响产物。

## 工具与环境

- PlatformIO 刷写时用 `--upload-port <串口>` 指定设备端口；当前 PlatformIO 版本不支持 `pio run` 的 `-p`。
- 清理 PlatformIO 构建产物用 `pio run -e <环境> -t clean`，不要递归删除。
- 环境与工具优先用 Homebrew 安装；装不了时先列方案让用户选，不自行改用别的方式。
- 在子目录工作区执行命令时不要再给当前目录前缀递归 glob；用 `rg --files` 或明确路径，避免 zsh 无匹配报错。
- 文件清理或移动必须逐项检查退出状态再报告成功；目标重名时先改用唯一路径，别只打印成功掩盖失败。
- zsh 脚本不要用保留变量名 `status` 存退出码，用 `mv_rc`、`exit_code` 等，并在后续动作前检查。
- 搜索含反引号、美元符号的文本时，搜索式必须用单引号或作为独立参数传入，禁止放进会触发命令替换的双引号。
- 调用虚拟环境里的工具前先确认可执行文件存在，用 `command -v` 定位，不要沿用上次会话的路径假设。
- 项目虚拟环境的 pyserial 为 3.5，创建串口监听器不要用 `do_not_open`；先 `Serial(port=None, ...)` 再
  设端口并 `open()`。
- CMake 的 GLOB 不会因目录新增文件自动重扫，往组件里补文件后必须 `idf.py reconfigure` 再构建。
- 调试 Codex 插件 hook 时要同时核对 hook 脚本返回码、插件缓存 `hooks.json` 的哈希与 `config.toml` 的
  `trusted_hash`；Codex 不展开 `${CLAUDE_PLUGIN_ROOT}`，`command` 必须写绝对路径且解释器与脚本写在同一
  字符串里；改完要重算 SHA256 并在无 Codex 实例运行时同步 `config.toml`。

## 工程教训

- **microWakeWord 流式输入**：模型输入形状 `[1, stride, 40]` 的 `stride` 是连续特征帧的分组步幅——
  逐帧填满后才推理一次，不得实现成每帧移动一次的重叠滑动窗口；改推理代码必须对照 ESPHome 官方
  `StreamingModel::perform_streaming_inference` 并跑步幅回归测试。
- **提示音资源**：`voice_prompt_data.h` 必须只含 WAV 的 `data` 区块 PCM，不能按固定 44 字节跳过 WAV 头，
  macOS 生成的 WAV 可能带额外元数据区块。
- **别拿手机照片判断颜色**：拍暗色小屏幕白平衡会明显跑偏，排查多轮照片得出的「颜色不对」结论本身不可靠，
  以肉眼直接看屏幕为准。
- **文档清理**：包含外部项目下载、刷机、环境安装或后续删除计划的历史记录，即使无代码引用也必须保留，
  不能仅凭「无运行时引用」判定无用。
- **Colab 依赖**：改或降级 Python 依赖后必须重启运行时再按顺序执行初始化单元格，重跑 `pip install`
  换不掉已加载的模块。
- **PowerShell**：批量生成对象时先收集到 `$results`，再 `$results | Format-Table`。
