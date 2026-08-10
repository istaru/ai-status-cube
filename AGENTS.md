# 项目开发约定

- PlatformIO 刷写时使用 `--upload-port <串口>` 指定设备端口；当前项目的 PlatformIO 版本不支持 `pio run` 的 `-p` 参数。
- 清理 PlatformIO 构建产物使用 `pio run -e <环境> -t clean`，不要使用递归删除命令。
- 在子目录工作区执行命令时，不要再给当前目录前缀递归 glob；优先用 `rg --files` 或明确路径，避免 zsh 无匹配直接报错。
