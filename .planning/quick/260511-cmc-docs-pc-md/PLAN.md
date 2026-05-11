---
status: complete
created: "2026-05-11"
quick_id: "260511-cmc"
slug: "docs-pc-md"
---

# Quick Task: docs/pc端使用指南.md 重写

## 目标

根据现有 PC sidecar contract、发布回归矩阵和团队交付门禁，把 `docs/pc端使用指南.md` 从命令说明改写为 PC 团队可执行的集成 SOP。

## 范围

- 重写 PC 端使用指南的信息架构和正文。
- 保留真实 CLI 契约、交付包路径、标准调用链路、stdout JSON、退出码和验收门禁。
- 不修改 CLI 实现、构建脚本或交付 zip。

## 验证

- 复核文档中的命令、字段名和脚本名与 `src/cli.ts`、`package.json`、`scripts/pc-sidecar-smoke.mjs` 一致。
- 检查 Markdown 结构、关键章节和 Git diff。
