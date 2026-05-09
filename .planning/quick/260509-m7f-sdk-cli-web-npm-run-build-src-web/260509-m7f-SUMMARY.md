---
quick_id: 260509-m7f
status: complete
date: 2026-05-09
---

# Quick Task 260509-m7f Summary

## Completed

- 新增 `tsconfig.package.esm.json`，让 SDK/CLI ESM 包构建只覆盖 `src/index.ts`、`src/sdk.ts`、`src/cli.ts`、`src/kicad/**`、`src/disa/**`、`src/sexpr/**`。
- 将 `npm run build` 改为 `build:package`，并拆分 `build:package:esm`、`build:package:cjs`、`build:web`、`build:web:modules`。
- 将 schematic round-trip 和性能基线脚本的 Web renderer 依赖从 `dist/web` 迁到显式 `dist-web-modules`。
- 新增 `scripts/minify-package-output.mjs`，用第三方工具 Terser 对 `dist` / `dist-cjs` 中的发布 JS 进行 `compress + mangle`，保持 sourcemap 关闭并移除注释。
- 新增 `scripts/validate-npm-pack-dry-run.mjs`，校验 npm dry-run 包的条目数、压缩/解压体积、禁止路径和公开入口文件。
- 同步 PC/release 文档与 GSD 状态，并按 `.gitignore` 规则从索引移除已跟踪的 validation 报告，保留本地文件。

## Verification

- `npm run build`：通过，且 `dist/web` 未生成。
- `npm run build:web:modules`：通过。
- `npm run validate:schematic -- --no-require-kicad-cli --report .planning/validation/schematic-roundtrip-report.json`：通过。
- `npm run test`：26 个测试文件、208 个用例通过。
- `npm run package:pc:dry-run`：通过，112 个条目，压缩约 73.07KB，解压约 337.963KB，并校验禁止路径、公开入口和 JS 压缩状态。
- `npm run pc:sidecar:smoke`：通过。
- `npm run build:web`：通过，首屏 JS gzip 178.078KB / 220KB，无 sourcemap，无重 chunk preload。
- `node scripts/performance-baseline.mjs --chunks-only`：通过。
- `npm run release:matrix`：通过。
- `npm run build:package:cjs`：通过。
