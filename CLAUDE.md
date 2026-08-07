# 项目开发约定

## 三方职责划分（最高约定，先看这条）

- **`firmware/`（真机固件）＝ 唯一看效果的地方。** 任何「这样改好不好看 /
  动画对不对 / 验收通过没有」都以真机跑出来的画面为准，不存在第二个效果口径。
- **`daemon/`（电脑端采集器）＝ 只负责数据源的收集与发送。** 采集各 AI 工具状态、
  天气、系统信息，组装状态帧推给摆件。**不做任何渲染，不承担预览职责**
  （原终端模拟器 `sim_cube.py` 已删除）。改 daemon 只该改数据，不该改「长什么样」。
- **`docs/sim_cube_preview.html`（浏览器预览页）＝ 页面的排版与交互的事实来源。**
  布局、字段位置、配色、动画节拍、页面切换交互都先在这里定稿，固件照着实现。
  它是设计稿，不是效果验收口径——**验收看固件**。

数据流：`daemon` 出数据 → `docs/sim_cube_preview.html` 定排版 → `firmware` 出效果。

## 运行环境约定

- **验证工作只在 macOS 上进行**：编译构建、烧录真机、运行测试等一切「验证」
  动作都放到 macOS 环境做。
- **Windows 环境不做验证**：只负责写代码、改文档，不要在本机跑构建、测试或
  真机烧录。

## UI 预览同步（重要，每次都要做）

只要改动涉及摆件 UI 的排版、配色、文案、交互，**必须先改
`docs/sim_cube_preview.html`**，再让真机固件（`firmware/src/pages/` 下各页面模块）
跟着它同步，以 `docs/sim_cube_preview.html` 为像素级基准。反过来也一样：
先在固件上试出来的效果，定稿后要回写进预览页，两边不能有分叉。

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
