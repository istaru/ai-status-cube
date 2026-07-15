# 领域文档

工程技能在探索代码库时应如何消费本仓库的领域文档。

## 探索之前，先读这些

- 仓库根目录的 **`CONTEXT.md`**；或
- 若存在根目录 **`CONTEXT-MAP.md`**——它指向每个上下文各自的 `CONTEXT.md`，读与主题相关的那几份。
- **`docs/adr/`** —— 读与将要动手的区域相关的 ADR。多上下文仓库还要看 `src/<上下文>/docs/adr/` 里的局部决策。

若上述文件不存在，**静默继续**。不要指出缺失，也不要上来就建议创建——`/domain-modeling` 技能（经由 `/grill-with-docs` 与 `/improve-codebase-architecture` 触达）会在术语或决策真正敲定时惰性创建它们。

## 文件布局

单上下文仓库（本仓库即此，绝大多数仓库也是）：

```
/
├── CONTEXT.md
├── docs/adr/
│   ├── 0001-lan-push-architecture.md
│   └── …
└── daemon/
```

多上下文仓库（以根目录出现 `CONTEXT-MAP.md` 为标志）：

```
/
├── CONTEXT-MAP.md
├── docs/adr/                          ← 全系统决策
└── src/
    ├── ordering/
    │   ├── CONTEXT.md
    │   └── docs/adr/                  ← 上下文局部决策
    └── billing/
        ├── CONTEXT.md
        └── docs/adr/
```

## 使用词表的词汇

当输出要点名某个领域概念（议题标题、重构提案、假设、测试名）时，用 `CONTEXT.md` 里定义的术语，不要漂移到词表明确「避免」的同义词。

需要的概念还不在词表里？这本身就是信号——要么你在发明项目不用的语言（重新考虑），要么存在真实缺口（记下来交给 `/domain-modeling`）。

## 标注 ADR 冲突

若输出与既有 ADR 相悖，显式指出而不是默默推翻：

> _与 ADR-0007（事件溯源订单）相悖——但值得重开，因为……_
