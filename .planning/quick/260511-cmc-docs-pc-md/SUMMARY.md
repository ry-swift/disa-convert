---
status: complete
completed: "2026-05-11"
quick_id: "260511-cmc"
slug: "docs-pc-md"
---

# Summary

已将 `docs/pc端使用指南.md` 重写为 PC 团队集成 SOP。

## 完成内容

- 前置团队职责边界，明确 Toolkit、PC 客户端、QA/联调和发布负责人各自交付证据。
- 固化 runtime zip、`dist/cli.js`、Node runtime、`nodePath` / `cliPath` 的生产安装约定。
- 将 PC 业务链路整理为 `inspect -> validate -> convert --format gsch-symbol-lib`。
- 保留 Node/Electron、Qt/C++、C#/.NET、Rust、Python 的参数数组调用示例。
- 修正 stdout JSON 示例字段为当前 CLI 实际使用的 `sizeBytes`。
- 补充安全稳定性要求、验收清单、发布门禁、故障排查和版本变更管理。

## 验证

- `git diff --check` 通过。
- `npm run pc:sidecar:smoke:dist` 通过，输出 `PC sidecar smoke passed.`。
- 已核对 `src/cli.ts` 的 `schemaVersion`、`outputFiles.sizeBytes`、退出码和参数名。

## 备注

`docs/` 和 `.planning/` 目录当前被 `.gitignore` 忽略；本次修改仍已写入工作区本地文件。
