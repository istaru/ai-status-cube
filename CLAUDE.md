# 项目开发约定

## UI 预览同步（重要，每次都要做）

只要改动涉及摆件 UI 的代码（`daemon/sim_cube.py` 的页面渲染逻辑、布局、配色、
文案等），**必须同步修改 `docs/sim_cube_preview.html`**，让它保持和最新效果一致。

原因：`sim_cube.py` 是终端文字版模拟器，只能在命令行里看；
`docs/sim_cube_preview.html` 是可以直接用浏览器打开的像素屏效果预览。
两者渲染的页面语义（总览页 / 时钟页 / 系统页的内容、状态、配色规则）必须保持
一致，不能只改一处。真机固件（`firmware/src/pages/` 下各页面模块）也应同步更新，
以 `docs/sim_cube_preview.html` 为像素级基准。

涉及的具体对应关系：
- 页面布局/字段/配色改了 → `sim_cube_preview.html` 里对应页面的 HTML/CSS 也要改
- 屏幕尺寸、分辨率相关的改动 → `sim_cube_preview.html` 的 `.cube` / `.screen` 尺寸
  也要同步换算（当前基准：2.0 寸 ST7789，320×240，见 `docs/adr/0004-语音优先-esp32s3.md`）
- 固件 `firmware/src/pages/page_*.cpp` 的渲染逻辑也应同步更新，与预览保持视觉一致
- 配网网页（E1）的唯一事实来源是 `docs/配网页面预览.html`（浏览器直接预览），
  编译时由 `firmware/tools/gen_portal_page.py` 自动生成 `firmware/src/portal_page.h`
  （已 gitignore），**不要手改生成文件**；改配网页只改 docs 那份即可

## Git 约定

- 本仓库远程为 `origin`（https://github.com/istaru/ai-status-cube.git）。回答
  仓库配置相关问题前必须先用 `git remote -v` 等命令实际确认，不要凭印象断言
  （曾错误声称"没有配置远程"）。
- 本机没有安装 `gh` CLI，GitHub 操作用 git 命令完成。

## Agent skills

### 议题跟踪器

本仓库的议题与规格以本地 Markdown 存放在 `.scratch/` 下。见 `docs/agents/议题跟踪器.md`。

### 分流标签

五个规范分流角色使用默认同名标签。见 `docs/agents/分流标签.md`。

### 领域文档

单上下文布局：根目录 `CONTEXT.md` + `docs/adr/`。见 `docs/agents/领域文档.md`。
