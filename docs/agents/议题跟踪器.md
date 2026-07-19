# 议题跟踪器：本地 Markdown

本仓库的议题与规格（规格即你可能熟悉的 PRD）以 Markdown 文件形式存放在 `.scratch/` 下。

## 约定

- 每个特性一个目录：`.scratch/<特性-slug>/`
- 规格是 `.scratch/<特性-slug>/spec.md`
- 实现工单一票一文件：`.scratch/<特性-slug>/issues/<NN>-<slug>.md`，从 `01` 起编号——绝不把所有工单合并成一个文件
- 分流状态记录在每个工单文件顶部附近的 `Status:` 行（角色字符串见 `triage-labels.md`）
- 评论与讨论历史追加到文件底部的 `## Comments` 标题之下

## 当某个技能说「发布到议题跟踪器」

在 `.scratch/<特性-slug>/` 下新建文件（目录不存在则先创建）。

## 当某个技能说「获取相关工单」

读取被引用路径的文件。用户通常会直接给出路径或工单编号。

## 寻路（Wayfinding）操作

供 `/wayfinder` 使用。**地图**是一个文件，每张工单对应一个**子票**文件。

- **地图**：`.scratch/<课题>/map.md` —— 包含 备注 / 已定决策 / 迷雾 三部分的正文。
- **子票**：`.scratch/<课题>/issues/NN-<slug>.md`，从 `01` 起编号，问题写在正文里。`Type:` 行记录票型（`research`/`prototype`/`grilling`/`task`）；`Status:` 行记录 `claimed`/`resolved`。
- **阻塞**：文件顶部附近一行 `Blocked by: NN, NN`。所列文件全部 `resolved` 后该票解除阻塞。
- **前沿**：扫描 `.scratch/<课题>/issues/` 中开放、未被阻塞、未被认领的文件；编号最小者优先。
- **认领**：动工前先把 `Status:` 设为 `claimed` 并保存。
- **解决**：在 `## Answer` 标题下追加答案，`Status:` 设为 `resolved`，然后把上下文指针（要点 + 链接）追加到 `map.md` 的「已定决策」。
