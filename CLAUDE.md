# 项目开发约定

## UI 预览同步（重要，每次都要做）

只要改动涉及摆件 UI 的代码（`daemon/sim_cube.py` 的页面渲染逻辑、布局、配色、
文案等），**必须同步修改 `docs/sim_cube_preview.html`**，让它保持和最新效果一致。

原因：真实固件还没开发（见 `docs/PLAN.md` 阶段三），`sim_cube.py` 是终端文字版
模拟器，只能在命令行里看；`docs/sim_cube_preview.html` 是可以直接用浏览器打开的
像素屏效果预览，是用户实时查看 UI 改动效果的主要方式。两者渲染的页面语义（总览页
/ 时钟页 / 系统页的内容、状态、配色规则）必须保持一致，不能只改一处。

涉及的具体对应关系：
- 页面布局/字段/配色改了 → `sim_cube_preview.html` 里对应页面的 HTML/CSS 也要改
- 屏幕尺寸、分辨率相关的改动 → `sim_cube_preview.html` 的 `.cube` / `.screen` 尺寸
  也要同步换算（当前基准：2.0 寸 ST7789，320×240，见 `docs/adr/0004-voice-first-esp32s3.md`）
