# 采集器用 Python（跨平台），固件用 C++（PlatformIO）

采集器必须支持 macOS / Windows / Linux 三平台（用户明确要求），Python 在三平台上进程检测、文件监听、WebSocket 服务的生态最全，日志路径与进程探测差异收敛到一个平台适配层。固件采用 Arduino 生态的 C++（PlatformIO + TFT_eSPI/LVGL），与量产品同路线，渲染性能和内存余量优于 MicroPython；开发期用模拟渲染/串口调试弥补「无热重载」的迭代成本。

## 已考虑的备选

- MicroPython 固件：REPL 热改代码、上手快，但 UI 流畅度与内存余量差，且商品化时终须重写，被否。
- ESPHome：配置化省代码，但「高亮行 + 角标」等定制 UI 与框架冲突，被否。
- Go/Rust 单二进制采集器：分发体验好，但对自用原型收益小，迭代速度不如 Python；若将来商品化需要免安装分发再迁移。
