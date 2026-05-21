# Roadmap: KiCad Web Interop Renderer

## Overview

项目已经从 `.kicad_sym` 符号互通演进到 KiCad Web/PC 互操作工具包：以 TypeScript KiCad S-expression CST、Typed AST 和 Domain IR 为唯一业务真相，SVG、PixiJS、Web UI、Node API、CLI 和 PC sidecar 都只是同一份 IR 的投影或适配层。

完整历史路线按里程碑归档。当前文件只保留 shipped milestone 索引和下一阶段候选方向，新的 active milestone 应通过 `$gsd-new-milestone` 重新生成 requirements 和 roadmap。

## Milestones

- ✅ **v2.2 Universal Symbol Dialect Toolkit** — Phases 16-23，shipped 2026-05-21；archive: [v2.2-ROADMAP.md](./milestones/v2.2-ROADMAP.md)、[v2.2-REQUIREMENTS.md](./milestones/v2.2-REQUIREMENTS.md)、[v2.2-MILESTONE-AUDIT.md](./milestones/v2.2-MILESTONE-AUDIT.md)。
- ✅ **v2.1 Web Performance Optimization** — Phase 15 completed 2026-05-08；formal archive still pending if historical docs need consolidation.
- ✅ **v2.0 KiCad Schematic Web Interop** — Phases 8-14 shipped 2026-05-08；archive: [v2.0-ROADMAP.md](./milestones/v2.0-ROADMAP.md)、[v2.0-REQUIREMENTS.md](./milestones/v2.0-REQUIREMENTS.md)、[v2.0-MILESTONE-AUDIT.md](./milestones/v2.0-MILESTONE-AUDIT.md)。
- ✅ **v1.0 Baseline** — `.kicad_sym` 导入、AST/IR、SVG/PixiJS 渲染、基础编辑和 `.kicad_sym` 导出闭环。

## Latest Shipped Milestone

### v2.2 Universal Symbol Dialect Toolkit

**Status:** shipped 2026-05-21
**Scope:** 将现有 KiCad/DISA/Web 能力抽成跨端工具包，新增 `gsch_symbol_lib` dialect、无扩展名文本导入导出、Node API/worker parser boundary、CLI/PC sidecar contract，以及 `4xxx.kicad_sym` -> DISA JSON/XML -> KiCad/GSch 的语义回转 gate。

Delivered phases:

- Phase 16: Core SDK And Package Boundary — 3/3 plans complete.
- Phase 17: Symbol Dialect Registry And GSch Adapter — 3/3 plans complete.
- Phase 18: Web Format Registry Integration — 3/3 plans complete.
- Phase 19: CLI And PC Integration Contract — 3/3 plans complete.
- Phase 20: Release Matrix And Regression Gates — 3/3 plans complete.
- Phase 21: Text Upload Import And Export For GSch Symbol Libraries — 3/3 plans complete.
- Phase 22: Node Backend Parser Service And Parser Provider Evaluation — 1/1 plan complete.
- Phase 23: DISA Round Trip Strict Parity For 4xxx KiCad Symbols — 3/3 plans complete.

Final release gate:

- `pnpm run release:matrix` PASS on 2026-05-21.
- Full Vitest run PASS: 29 files / 220 tests.
- PC sidecar smoke PASS.
- Web production build PASS; first-screen JS gzip 159.118 KB under 220 KB budget.
- DISA report PASS: four routes `ok: true` and `semanticChangeCount: 0`; byte/canonical differences remain informational.

## Current Status

**Latest completed milestone:** v2.2 Universal Symbol Dialect Toolkit.
**Active milestone:** none; start the next milestone with `$gsd-new-milestone`.

## Future Candidates

These items are intentionally outside v2.2 and should be re-evaluated during future milestone definition:

- `.kicad_pcb` board import, render and edit.
- `.kicad_mod` footprint geometry import, render and edit.
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model.
- Full SPICE simulation and ERC replacement.
- Backend upload queue, tenant rate limiting and API-level abuse controls.
- Multi-sheet high-volume schematic benchmark fixtures.
- True Python kicad-happy analyzer integration once the runtime standardizes on Python 3.10+.
- Native C/C++ dynamic library or WASM component embedding after the CLI/sidecar path is validated.
- Additional KiCad-like symbol dialects after the `gsch_symbol_lib` registry contract proves stable.
