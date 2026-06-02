# Roadmap: v3.0 C++ Core Reimplementation

## Overview

v3.0 在不推倒现有 TypeScript 生产实现的前提下，引入 C++20 core 作为未来 native / WASM / PC in-process 集成基础。TypeScript 在整个迁移期继续作为生产 provider 和 oracle；C++ provider 只有通过 parity、性能、安全和发布门禁后才允许切默认。

## Milestone Goals

- 新增 `cpp/` 子树，建立 CMake、CTest、GoogleTest、CLI、C ABI、WASM bridge 和供应链边界。
- C++ core 逐步追平 S-expression CST、KiCad document root、symbol/schematic AST、IR、dialect registry、serializer、semantic diff、DISA JSON/XML。
- CLI、C ABI、WASM、Node API provider 均复用稳定 JSON DTO，字段对齐现有 SDK 的 `ok`、`formatId`、`kind`、`metrics`、`diagnostics`、`artifacts`。
- 默认 provider 保持 `current-typescript`，直到 cutover gate 明确通过。

## Phases

| Phase | Name | Goal | Requirements |
|-------|------|------|--------------|
| 24 | C++ Architecture And Migration Baseline | 建立 C++ 工程、DTO、C ABI、WASM bridge、provider 占位和 TS oracle 对比基线。 | CXX-01, CXX-02, CXX-03, CXX-04 |
| 25 | S-expression CST Parser/Printer | 实现 token、span、sourceText、未知节点保留和资源限制，并覆盖 canonical round-trip。 | CST-01, CST-02 |
| 26 | Symbol Library Core | 重写 symbol AST/IR、`.kicad_sym`、`gsch_symbol_lib`、serializer 和 semantic diff。 | SYM-01, SYM-02 |
| 27 | Schematic Core | 重写 schematic AST/IR、基础编辑/连接语义结构和 serializer。 | SCH-01, SCH-02 |
| 28 | DISA And Export Matrix | 重写 DISA JSON/XML import/export，并建立 KiCad native / DISA / GSch strict parity。 | DISA-01, DISA-02 |
| 29 | Native CLI/API Provider | 交付 `kicad-interop-cpp import/export/convert/inspect/validate`，接入 Node provider registry。 | PROV-01, PROV-02 |
| 30 | WASM Web Provider | 用 Emscripten/embind 暴露 JSON-string API，Web 端 feature flag 接入 `cpp-wasm`。 | PROV-03 |
| 31 | Cutover Gate And Docs | C++ 通过 release matrix、性能/安全门禁和 semantic diff 后才允许切默认 provider。 | OPS-01, OPS-02 |

## Success Criteria

- 每个 C++ 阶段都有 CTest/GoogleTest 覆盖，并至少有一个跨实现 parity gate。
- C++ native/WASM provider 不在 parity gate 前成为默认 provider。
- C ABI 和 WASM API 始终只暴露 UTF-8 JSON 字符串和显式释放函数，不泄漏 STL ABI。
- `pnpm run release:matrix` 在迁移期保持通过；C++ 专项门禁作为增量 gate 加入。

## Current Phase

**Phase 24: C++ Architecture And Migration Baseline** is complete. Next up is **Phase 25: S-expression CST Parser/Printer**.

## Historical Milestones

- ✅ **v2.2 Universal Symbol Dialect Toolkit** — Phases 16-23，shipped 2026-05-21；archive: [v2.2-ROADMAP.md](./milestones/v2.2-ROADMAP.md)、[v2.2-REQUIREMENTS.md](./milestones/v2.2-REQUIREMENTS.md)、[v2.2-MILESTONE-AUDIT.md](./milestones/v2.2-MILESTONE-AUDIT.md)。
- ✅ **v2.1 Web Performance Optimization** — Phase 15 completed 2026-05-08；formal archive still pending if historical docs need consolidation.
- ✅ **v2.0 KiCad Schematic Web Interop** — Phases 8-14 shipped 2026-05-08；archive: [v2.0-ROADMAP.md](./milestones/v2.0-ROADMAP.md)、[v2.0-REQUIREMENTS.md](./milestones/v2.0-REQUIREMENTS.md)、[v2.0-MILESTONE-AUDIT.md](./milestones/v2.0-MILESTONE-AUDIT.md)。
- ✅ **v1.0 Baseline** — `.kicad_sym` 导入、AST/IR、SVG/PixiJS 渲染、基础编辑和 `.kicad_sym` 导出闭环。

## Future Candidates

These items remain outside v3.0 unless a later milestone explicitly scopes them:

- `.kicad_pcb` board import、render and edit.
- `.kicad_mod` footprint geometry import、render and edit.
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model.
- Full SPICE simulation and ERC replacement.
- Full Web Vue/Pixi rewrite.
