# Roadmap: KiCad Web Interop Renderer

## Overview

项目已经从 `.kicad_sym` 符号互通演进到 KiCad Web 互通核心：以 TypeScript KiCad S-expression CST、Typed AST 和 Domain IR 为唯一业务真相，SVG、PixiJS 和 Web UI 只作为同一份 IR 的投影。

完整历史路线已按里程碑归档，当前文件只保留 shipped milestone 索引和后续候选方向，避免 ROADMAP 在后续迭代中持续膨胀。

## Milestone v2.0 KiCad Schematic Web Interop

**Status:** shipped 2026-05-08.
**Archive:** `.planning/milestones/v2.0-ROADMAP.md`、`.planning/milestones/v2.0-REQUIREMENTS.md`、`.planning/milestones/v2.0-MILESTONE-AUDIT.md`.

### Phase 8: KiCad Document Core Unification

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 9: Schematic Parser And Lossless Round Trip

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 10: Schematic Rendering Pipeline

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 11: Schematic Editing Commands

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 11.1: DISA Symbol Library Import Export Interop

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 12: NetGraph Connectivity Semantics

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 13: KiCad Round Trip Validation Harness

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 14: Scale Security And Product Handoff

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

## Other Completed Milestones

- [x] **v1.0 Baseline** - 建立 `.kicad_sym` 导入、AST/IR、SVG/PixiJS 渲染、基础编辑和 `.kicad_sym` 导出闭环。

## Current Status

**Latest shipped milestone:** v2.0 KiCad Schematic Web Interop, shipped 2026-05-08.

**Milestone evidence:**

- v2.0 phases complete: 8/8.
- v2.0 plans complete: 28/28.
- v2.0 requirements satisfied: 35/35.
- Milestone audit: PASS.
- Last validation run: `npm run typecheck`, `npm test`, `npm run build`, `npm run build:web`, and `npm run validate:schematic -- --no-require-kicad-cli --report .planning/validation/schematic-roundtrip-report.json` all passed.

## Next Milestone

No active milestone is currently defined.

Use `$gsd-new-milestone` to start the next scoped planning cycle. Continue phase numbering after Phase 14 unless the next milestone intentionally creates an inserted decimal phase.

## Future Candidates

These items are intentionally outside v2.0 and should be re-evaluated during the next milestone definition:

- `.kicad_pcb` board import, render and edit.
- `.kicad_mod` footprint geometry import, render and edit.
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model.
- Full SPICE simulation and ERC replacement.
- Backend upload queue, tenant rate limiting and API-level abuse controls.
- Multi-sheet high-volume schematic benchmark fixtures.
- True Python kicad-happy analyzer integration once the runtime standardizes on Python 3.10+.
