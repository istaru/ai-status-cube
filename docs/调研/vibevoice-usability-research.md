# VibeVoice 可用性调研

> 调研对象：https://github.com/microsoft/VibeVoice
> 调研日期：2026-08-19
> 调研目的：评估 microsoft/VibeVoice 能否用于本项目（YOY/佑伊 AI 状态摆件，aicube）。

## 0. 结论速览

| 维度 | 结论 |
|---|---|
| 仓库是否真实存在 | 是，URL 真实有效，未重定向到别的 org/名字（来源：GitHub 页面标题 "microsoft/VibeVoice: Open-Source Frontier Voice AI"，52.9k stars，6k forks） |
| 它是什么 | 微软开源的"前沿语音 AI 模型族"，包含 TTS 与 ASR 两类模型；仓库本身是 Python 研究框架（Python 100%），不是 C/C++ 库，也不是端侧推理引擎 |
| 许可证 | MIT（来源：仓库根 `LICENSE` 文件，"MIT License, Copyright (c) 2025 Microsoft"） |
| 能否直接跑在 ESP32-S3 固件 | **不能**（见 §3a） |
| 能否跑在 daemon 端做 TTS 再推音频 | **有条件能**，但 TTS 代码已从仓库移除，只能依赖 HF Transformers 集成或 Realtime-0.5B，且官方声明仅限研究用途（见 §3b） |
| 能否作为开发期工具 | **有条件能**，适合生成参考音频/离线评测（见 §3c） |

## 1. 仓库真实性核查

- 直接抓取 https://github.com/microsoft/VibeVoice ，页面正常返回，标题为 "GitHub - microsoft/VibeVoice: Open-Source Frontier Voice AI"。
- 未发生跨 org/跨名字重定向，URL 即真实地址。
- 仓库统计：52.9k stars、6k forks、140 commits、24 contributors、main 分支 4 branches / 0 tags（来源：GitHub 仓库首页侧栏与文件列表）。
- 注意：本调研中 WebFetch 因后端"思考模式"报错无法使用，改用 Playwright 直接读取 GitHub 页面快照与 `curl` 读取 `LICENSE` 原文。

## 2. 这个库是干什么的

### 2.1 解决的问题

VibeVoice 是一个**模型族**，同时覆盖两类任务（来源：README "Overview" 段）：

- **TTS（文本转语音）**：VibeVoice-TTS-1.5B（长篇多说话人，单次可合成 90 分钟、最多 4 个说话人）与 VibeVoice-Realtime-0.5B（实时流式 TTS，首音 ~300ms）。
- **ASR（语音识别）**：VibeVoice-ASR-7B（长篇语音转写，单次处理 60 分钟，输出 Who/When/What 结构化结果，支持自定义热词）。

核心创新点：使用 7.5Hz 超低帧率的连续语音 tokenizer（Acoustic + Semantic），LLM（基座为 Qwen2.5 1.5b）理解文本上下文 + diffusion head 生成声学细节（来源：README "Overview" 段）。

注意：**不是** VAD、不是降噪、不是单纯语音克隆，但 TTS 模型支持多说话人/跨语言/表达性语音，可间接用于"类语音克隆"的长篇对话生成。

### 2.2 形态

- **Python 研究框架**：仓库语言占比 Python 100%（来源：GitHub 仓库侧栏 "Languages"）。
- 目录结构：`vibevoice/`（主包）、`finetuning-asr/`（ASR 微调）、`vllm_plugin/`（vLLM 推理插件）、`demo/`（Colab notebook）、`docs/`、`pyproject.toml`（来源：仓库文件列表）。
- 模型权重托管在 HuggingFace（`huggingface.co/microsoft/VibeVoice-*`），仓库内不含权重。
- 不是 C/C++ 库；唯一的 C/C++ 推理引擎是**独立仓库** `microsoft/VibeASR.cpp`，仅针对 ASR-BitNet（来源：README "News" 2026-07-23 条目及 Models 表格）。

### 2.3 模型与体量

| 模型 | 参数量 | 权重 | 推理形态 | 来源 |
|---|---|---|---|---|
| VibeVoice-ASR-7B | 7B | HF: VibeVoice-ASR | GPU/PyTorch，另有 vLLM 加速 | README Models 表 |
| VibeVoice-ASR-BitNet | — | 4.62GB → 量化后 1.58GB | **CPU** 推理（I8_S + I2_S 异构量化），3+ CPU 线程即可 RTF<1，无需 GPU；引擎在 `microsoft/VibeASR.cpp` | README News 2026-07-23 |
| VibeVoice-TTS-1.5B | 1.5B | HF: VibeVoice-1.5B | PyTorch/Transformers | README Models 表 |
| VibeVoice-Realtime-0.5B | 0.5B | HF: VibeVoice-Realtime-0.5B | PyTorch，~300ms 首音延迟 | README §3 VibeVoice-Streaming |

### 2.4 平台与依赖

- Python ≥ 3.10（来源：`pyproject.toml` 最近一次提交 "Upgrade minimum Python requirement to 3.10"）。
- 依赖 PyTorch / HuggingFace Transformers；TTS/ASR 主干为 LLM（Qwen2.5 1.5b）+ diffusion head，常规 PC 无 GPU 时仅 ASR-BitNet 可跑（且需 1.58GB 内存 + 3 线程）。
- **无端侧/嵌入式版本**。ASR-BitNet 的"edge CPU"指的是桌面级 CPU，不是微控制器。

### 2.5 许可证

- **MIT License**（来源：`https://raw.githubusercontent.com/microsoft/VibeVoice/main/LICENSE`，原文 "MIT License, Copyright (c) 2025 Microsoft"，全文为标准 MIT 文本，无额外商用限制条款）。
- **但 README 明确声明仅限研究用途**：原文 "We do not recommend using VibeVoice in commercial or real-world applications without further testing and development. This model is intended for research and development purposes only."（来源：README "⚠️ Risks and Limitations" 段）。
- 即：许可证法律层面 MIT 允许商用，但官方使用声明层面不推荐直接商用，需自行承担进一步测试与合规责任。

### 2.6 关键风险点：TTS 代码已从仓库移除

README "News" 2025-09-05 条目原文：

> "VibeVoice is an open-source research framework intended to advance collaboration in the speech synthesis community. After release, we discovered instances where the tool was used in ways inconsistent with the stated intent. Since responsible use of AI is one of Microsoft's guiding principles, **we have removed the VibeVoice-TTS code from this repository.**"

即 VibeVoice-TTS-1.5B 的**代码已从仓库移除**（权重仍在 HuggingFace，但仓库里只剩 `docs/vibevoice-tts.md` 文档与 demo）。VibeVoice-Realtime-0.5B 的代码与 Colab 仍在。ASR 部分代码完整。

## 3. 对照本项目分场景评估

### 3a. 直接跑在 ESP32-S3 固件上 —— 不能

硬证据：

- 最小模型 VibeVoice-Realtime-0.5B = **0.5B 参数**，权重 GB 量级；ESP32-S3 片内 SRAM 仅 ~512KB，外挂 PSRAM 通常 2~8MB，且无 GPU/无浮点稠密矩阵加速单元。
- 模型主干是 LLM（Qwen2.5 1.5b）+ diffusion head，依赖 PyTorch/Transformers，**无 C/C++ 端侧实现**。
- 即便是最激进的量化版本 ASR-BitNet，压缩后仍 **1.58GB**，且需要 3+ CPU 线程的桌面级 CPU（来源：README News 2026-07-23），ESP32-S3 完全不具备。
- 本项目固件为 ESP-IDF v6.0.2 + C/C++，无 Python 运行时。

结论：**不能**。与现有端侧 ESP-TTS（阶段5 已验收、轻量、纯 C）不在一个量级，无法替代。

### 3b. 跑在 daemon 端做 TTS，再把音频推给设备播放 —— 有条件能

可行性：

- daemon 是 PC/服务端程序，具备运行 PyTorch/Transformers 的条件；现有 TCP 推送通道可承载 PCM/编码音频流给设备播放。
- **VibeVoice-Realtime-0.5B**（0.5B、~300ms 首音、流式文本输入）是唯一现实可用的 TTS 选项，代码与 Colab 仍在仓库。
- VibeVoice-TTS-1.5B 的**代码已从仓库移除**（见 §2.6），只能走 HuggingFace Transformers 集成或自行 fork 历史版本，依赖性脆弱。

关键约束：

- **官方声明仅限研究用途**，不推荐商用（见 §2.5），产品化需自行做合规与稳定性测试。
- 即便 0.5B，首音 300ms + 模型加载/显存占用，对 daemon 部署形态有要求（建议有 GPU；纯 CPU 体验会下降）。
- 与现有 ESP-TTS 的关系：**补充而非替代**。ESP-TTS 端侧、零延迟、离线可用，适合状态提示短句；VibeVoice 适合高质量/多说话人/长篇表达性语音，但需联网 + daemon 算力。两者可按场景分流（短提示走端侧，长内容/高质量播报走 daemon 推流）。

结论：**有条件能**。条件是 daemon 具备 GPU、接受研究用途风险、并以 Realtime-0.5B 为接入点（不要依赖已被移除的 TTS-1.5B 代码）。

### 3c. 作为开发期工具（参考音频生成、离线 TTS 评测） —— 有条件能

- 可用 VibeVoice-Realtime-0.5B（或 HF 上的 TTS-1.5B 权重 + Transformers）离线生成中文参考音频，作为端侧 ESP-TTS 的音质/自然度对照基线。
- ASR-BitNet（1.58GB、CPU、`microsoft/VibeASR.cpp`）可离线转写真机唤醒词录音/语音指令，评估唤醒率与识别错误，作为开发期评测工具。
- 此场景完全在研究用途范围内，与官方声明一致，风险最低。

结论：**有条件能**，且是三个场景中最稳妥的用法。

## 4. 如果要用，下一步动作

1. **开发期评测先行（低风险）**：用 VibeVoice-Realtime-0.5B 的 Colab / HF Transformers 跑几段中文文本，生成参考音频，与现有 ESP-TTS 输出做主观音质对照，量化"端侧 vs 云端"差距，决定是否值得引入 daemon 侧 TTS。
2. **若决定上 daemon 侧 TTS**：以 VibeVoice-Realtime-0.5B 为唯一接入点（不要依赖已移除的 TTS-1.5B 代码），在 daemon 侧做推理服务，复用现有 TCP 推送通道把 PCM 流推给 aicube 播放；先在带 GPU 的开发机上验证端到端延迟与音质。
3. **跟踪仓库状态与合规**：TTS 代码曾被移除、官方声明仅研究用途，需定期关注仓库与 LICENSE 变化；产品化前做法务评估，并准备 fallback（继续用 ESP-TTS）以防政策收紧。

## 5. 备注

- 本项目调研笔记目录约定为 `docs/调研/`（已有 `调研-ESP-TTS-ESP-SR-ESP-ADF兼容性.md` 等），故本文件放在该目录下；文件名按任务要求用 `vibevoice-usability-research.md`，与既有中文前缀命名习惯略有不同。
- 本调研仅创建本文件，未修改其它文件。
