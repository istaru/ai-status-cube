# emilkowalski/skills 开源库调研

## 结论

`emilkowalski/skills` 不是一个需要在产品运行时引入的代码库，也不是动画组件库；它是一组给 AI 编程代理加载的设计工程技能文件，用来改善网页 UI 的设计判断、动效实现和动效审查。

仓库作者 Emil Kowalski 将自己在 Vercel、Linear 等团队积累的界面与动效经验整理成代理可执行的规则，目标是减少代理在缓动曲线、动画时长、性能、可访问性和组件选型上的常见误判。[仓库 README](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/README.md)

## 它包含什么

当前主分支提交 `9075d1724a831411ab5cf138dd9b5cd406ffc2e2` 包含 9 个技能：

- `emil-design-eng`：总的设计工程规则，覆盖动效、组件细节、手势、性能和无障碍。
- `animate`：从“是否应该动”开始，决定动效目的、实现工具、属性、曲线、时长、中断和退出方式，并直接写实现。
- `review-animations`：按严格标准审查已有动效，只报告问题和结论，不负责修改。
- `improve-animations`：扫描整个代码库的动效，输出按优先级排序的改进计划。
- `find-animation-opportunities`：找出值得增加动效的位置，同时明确哪些地方不该动。
- `animation-vocabulary`：把“弹一下”“从按钮长出来”等模糊描述转换成可用于沟通和提示词的动效术语。
- `apple-design`：整理 Apple/WWDC 风格的界面、材质、字体、手势和物理动效原则。
- `pick-ui-library`：从一份有明确偏好的前端库清单中选择组件、动效、图表、状态管理和样式库。
- `prototype`：在隔离页面里生成多个真正不同的 UI 方案，用切换器比较，选定后再合并到产品。

完整索引见 [README 的 Reference](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/README.md#reference)。

## 核心工作方式

它把“凭感觉做动画”变成一套有顺序的判断：

1. 先判断这个交互出现得多不多；键盘快捷操作、每天大量触发的动作通常不加动画。
2. 给动画指定目的，例如反馈、状态提示、空间连续性或避免突兀切换；说不出目的就不做。
3. 选择满足需求的最低成本工具，简单悬停和淡入优先用 CSS，只有弹簧、布局动画、退出动画或手势才引入 Motion。
4. 优先动画 `transform` 和 `opacity`，避免布局属性；入口通常用 `ease-out`，UI 动效默认控制在 300ms 内。
5. 动效必须同时处理可中断性、`prefers-reduced-motion` 和触摸设备的 hover 误触问题。

这些规则集中写在 [`animate/SKILL.md`](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/skills/animate/SKILL.md) 和 [`review-animations/SKILL.md`](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/skills/review-animations/SKILL.md)。

## 怎么安装

README 给出的安装命令是：

```bash
npx skills@latest add emilkowalski/skills
```

这会安装给代理使用的技能，不会把 React、Motion 或其他前端依赖加入当前项目；仓库本身也没有运行时包、构建入口或业务代码。[安装说明](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/README.md#install)

## 对当前 YOY 项目的价值

有价值的部分主要落在 `web/cube_preview.html`：

- 用 `find-animation-opportunities` 检查机器人摇摆、眨眼、天线灯呼吸、页面切换和电量横幅，判断每个动画是否有明确的状态提示作用。
- 用 `review-animations` 审查预览页的节拍、重复触发、性能和低动态偏好，避免为了“更活泼”堆动效。
- 用 `animation-vocabulary` 统一“工作中”“睡眠”“报错皱眉”等动画描述，方便后续让代理修改预览和固件时使用同一套词。
- `prototype` 适合探索单个页面或机器人动作方案，但它只适合网页预览，不应直接改动固件验收口径。

它对 `firmware/` 的帮助是设计规则参考，不是可直接链接的 C++ 代码；最终效果仍必须按本项目约定在真机固件上验收。`pick-ui-library` 对当前项目价值较低，因为 YOY 的主界面不是前端组件库场景。

## 判断

推荐安装，但只把它当作“网页预览与设计动效的代理规则集”，不要把它当作生产依赖。对当前仓库最值得先用的是 `review-animations` 和 `find-animation-opportunities`；如果要设计新交互，再使用 `prototype`。

### 来源

- [仓库 README（固定提交）](https://github.com/emilkowalski/skills/tree/9075d1724a831411ab5cf138dd9b5cd406ffc2e2)
- [`animate/SKILL.md`](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/skills/animate/SKILL.md)
- [`emil-design-eng/SKILL.md`](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/skills/emil-design-eng/SKILL.md)
- [`review-animations/SKILL.md`](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/skills/review-animations/SKILL.md)
- [`prototype/SKILL.md`](https://github.com/emilkowalski/skills/blob/9075d1724a831411ab5cf138dd9b5cd406ffc2e2/skills/prototype/SKILL.md)
