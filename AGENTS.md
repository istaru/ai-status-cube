# Codex 项目约定

## PowerShell

- 批量生成对象时先收集到 `$results`，再执行 `$results | Format-Table`。

## Colab 依赖重启

- 修改或降级 Python 依赖后，必须重启 Colab 运行时，再按顺序执行初始化单元格；仅重新执行 `pip install` 不能替换当前内核中已经加载的模块。

## 本地工具路径

- 调用项目虚拟环境中的工具前，先确认对应可执行文件实际存在；不存在时使用 `command -v` 或项目配置定位真实路径，不得沿用上一次会话中的路径假设。
- 项目虚拟环境中的 pyserial 为 3.5，创建串口监听器时不要使用 `do_not_open` 参数；应先用 `Serial(port=None, ...)` 创建未打开对象，再设置端口并调用 `open()`。
- 调试 Codex 插件 hook 时，必须同时核对 hook 脚本实际返回码、插件缓存中的 `hooks.json` 哈希与 `config.toml` 的 `trusted_hash`；Codex hook 的解释器和脚本必须写在同一个 `command` 字符串中，不要依赖单独的 `args` 字段；脚本单独返回 `0` 不代表 Codex 已成功执行该 hook。

## Shell 文本搜索

- 搜索 Markdown 或代码中的反引号、美元符号等 Shell 特殊字符时，搜索式必须使用单引号或作为独立参数安全传入，禁止放进会触发命令替换的双引号命令字符串。

## 文档清理

- 清理文档时，包含外部项目下载、刷机、环境安装或后续删除计划的历史记录，即使没有代码引用，也必须保留，不能仅凭“无运行时引用”判定为无用。

## microWakeWord 流式输入

- microWakeWord 模型输入形状 `[1, stride, 40]` 的 `stride` 表示连续特征帧的分组步幅：逐帧填满后才执行一次推理，不得把它实现成每帧移动一次的重叠滑动窗口；修改推理代码时必须对照 ESPHome 官方 `StreamingModel::perform_streaming_inference` 并运行步幅回归测试。
