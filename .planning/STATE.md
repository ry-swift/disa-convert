---
gsd_state_version: 1.0
milestone: v2.1
milestone_name: Web Performance Optimization
status: complete
stopped_at: Phase 15 complete; ready for v2.1 verification or milestone completion
last_updated: "2026-05-08T10:18:00.000Z"
last_activity: 2026-05-08
progress:
  total_phases: 1
  completed_phases: 1
  total_plans: 3
  completed_plans: 3
  percent: 100
---

# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-05-06)

**Core value:** 任意受支持的 KiCad 符号库和原理图都能在 Web 端高保真渲染，并且 Web 编辑后的 `.kicad_sym` / `.kicad_sch` 能无语义丢失地回到 KiCad 中打开、校验和渲染。
**Current focus:** v2.1 Web Performance Optimization — Phase 15 complete; ready for verification or milestone completion

## Current Position

Phase: 15 (performance-optimization-baseline) — COMPLETE
Plan: 3/3 complete
Status: Phase complete
Last activity: 2026-05-08

Progress: [██████████] 100%

## Milestone v2.1 Scope

This milestone optimizes the already shipped KiCad Web interop renderer without changing semantic contracts.

Target outcomes:

- Reproducible benchmark and bundle-size baseline for symbol and schematic sample workloads.
- First-wave hot-path fixes for duplicate text layout, array-spread bounds allocation, and unnecessary interaction re-rendering.
- PixiJS scene lifecycle plan that separates viewport transforms from IR-driven redraws and uses static-layer caching only where invalidation remains explicit.
- Web bundle plan for lazy renderer/export loading and narrower UI dependencies.
- Verification that v2.0 parser, renderer, DISA and schematic validation behavior remains intact.

## Quick Tasks Completed

The following v1 quick tasks remain relevant as foundation context:

| Date | Quick Task | Summary |
|------|------------|---------|
| 2026-04-29 | `260429-hox-kicad-sym` | 为浏览器工作台增加当前 KiCad 符号库的 `.kicad_sym` 下载导出入口。 |
| 2026-04-29 | `260429-k31-web-kicad-ir` | 支持 Web 端选择拖拽 KiCad 符号局部元素，将坐标回写到可导出的 `.kicad_sym`。 |
| 2026-04-29 | `260429-kqb-kicad-web-kicad-sym` | 支持 Web 端编辑符号文本、属性和 pin 关键参数。 |
| 2026-04-29 | `260429-l1g-kicad-web-kicad-sym` | 支持 Web 端编辑符号图元线宽并回写导出 `.kicad_sym`。 |
| 2026-04-29 | `260429-qgx-kicad-symbol-ir-json` | 支持从当前 Web 编辑态 `SymbolLibraryIR` 导出稳定 JSON 投影。 |
| 2026-05-07 | `260507-du3-kicad` | 增加 KiCad CLI 原理图 SVG 黄金基准，统一 NewStroke 字号缩放并支持 `~{...}` 上划线渲染。 |
| 2026-05-07 | `260507-ebh-kicad-pixi-pin-pin-kicad-newstroke` | 对齐 Pixi 原理图 pin 文本黄金标准，跳过 hidden pin 并保留 KiCad NewStroke 字号换算。 |
| 2026-05-07 | `260507-eo1-web-pin` | 修正 Web 原理图 NewStroke 可见笔画缩放和垂直 pin number 线外侧锚点，锁定 U5 密集 pin number 到 pin 线的间距并更新 `dist-web`。 |
| 2026-05-07 | `260507-d6e-docs-kicad-symbol-web-rendering-implemen` | 更新 Xpeedic 版 PPT，使其从旧版符号渲染专题升级为 v2.0 KiCad Web Interop 与原理图渲染/编辑演进叙事。 |
| 2026-05-08 | `260508-epr-disa-symbolpackage-json-dsym` | 增加 DISA SymbolPackage `.json.dsym` 导出，按 `SymbolIR` 生成对象池 JSON、Web payload/download 和 UI 导出入口。 |
| 2026-05-08 | `260508-gih-fast-xml-parser-xmlbuilder2-zod-disa-sym` | 用 `fast-xml-parser`、`xmlbuilder2`、`zod` 工程化 DISA XML 解析、写出和 canonical 对象池运行时校验。 |
| 2026-05-08 | `260508-h2t-code-simplification` | 抽取 SVG/download 共享工具，清理 unused 死代码，并配置 Vite manualChunks 降低 Web 主入口体积。 |
| 2026-05-08 | `260508-ki7-disa` | 合并符号库 DISA 导出入口，一次导出生成 XML 与 JSON，并让 PixiJS 原理图初始视口居中展示。 |
| 2026-05-08 | `260508-p1g-kicad-web` | 恢复 MY-STM32 原理图黄金基线，精简 bounds、PixiJS scene、工作台 helper 和导出 composable，并完成全量验证。 |
| 2026-05-08 | `260508-rpu-pixijs-cacheastexture` | 移除原理图 PixiJS 缩放内容层的 `cacheAsTexture` 路径，保留 render group 与 viewport-only transform，修复缩放失真。 |
| 2026-05-08 | `260508-tg8-web-kicad-svg-pixijs` | 修复 Web 原理图 KiCad SVG/PixiJS 还原差异：多单元 Reference 后缀、默认网格禁用、PixiJS pin 样式标记、A4 页面尺寸和当前 fixture 数量基线。 |

## Accumulated Context

### Decisions

Decisions are logged in PROJECT.md Key Decisions table.
Recent decisions affecting current work:

- Use KiCad S-expression CST as the lossless base layer for all KiCad documents.
- Keep Symbol IR and Schematic IR separate, but share the KiCad Document Core.
- Reuse existing `.kicad_sym` parser and renderer for `.kicad_sch` embedded `lib_symbols`.
- Introduce NetGraph before treating schematic edits as export-safe.
- Use KiCad CLI as golden KiCad compatibility oracle and kicad-happy as semantic analysis aid.

### Roadmap Evolution

- 2026-05-06: Milestone v2.0 added for KiCad schematic Web interoperability.
- 2026-05-06: Phase numbering continues from the prior roadmap; v2.0 starts at Phase 8.
- 2026-05-06: Phase 8 planned with context, research and three executable plans.
- 2026-05-06: Phase 8 completed and verified, establishing shared KiCad document core primitives, CST helpers and root contract.
- 2026-05-06: Phase 9 planned with context, research, validation strategy, pattern map and four executable plans.
- 2026-05-06: Phase 9 completed and verified, establishing `.kicad_sch` typed AST, Schematic IR and source-preserving serializer.
- 2026-05-06: Phase 10 planned with context, UI contract, research, validation strategy, pattern map and four executable plans.
- 2026-05-06: Phase 10 completed and verified, delivering SVG/PixiJS schematic rendering from `SchematicIR`.
- 2026-05-08: Phase 11 planned and completed, delivering IR-backed schematic editing commands, Web inspector integration and `.kicad_sch` materialization for supported edits.
- 2026-05-08: Phase 11.1 inserted after Phase 11: DISA Symbol Library Import Export Interop (URGENT).
- 2026-05-08: Phase 11.1 planned with context, research, four executable plans and validation checklist.
- 2026-05-08: Phase 11.1 completed, delivering DISA SymbolPackage XML/JSON import, canonical validation, Symbol IR conversion, Web import UI and XML/JSON DSYM export.
- 2026-05-08: Phase 12 planned and completed, delivering SchematicIR-derived NetGraph, label/no-connect/sheet pin diagnostics, stable snapshots and edit-after semantic diff fixtures.
- 2026-05-08: Phase 13 planned and completed, delivering TypeScript round-trip validation reports, KiCad CLI SVG export validation, equivalent component/net analysis and CI-ready schematic validation JSON.
- 2026-05-08: Phase 14 planned and completed, delivering schematic input limits, SVG/URL sanitization, large schematic PixiJS layer separation and Chinese support/architecture docs.
- 2026-05-08: Milestone v2.0 audit passed with 35/35 requirements satisfied, 8/8 phases verified and no critical integration gaps.
- 2026-05-08: Milestone v2.1 started for Web Performance Optimization after OMX performance review identified bundle weight, PixiJS full redraw churn, duplicate NewStroke layout and bounds allocation hotspots.
- 2026-05-08: Phase 15 plan 15-01 completed first-wave render hot-path optimizations: SVG NewStroke layout metrics reuse, single-pass bounds calculations, and removal of currently invisible hover-triggered schematic full redraw.
- 2026-05-08: Phase 15 plan 15-02 completed PixiJS scene lifecycle split: pan/zoom now update root transforms, stable content/connectivity layers use explicit cacheAsTexture, and controls layers remain interactive.
- 2026-05-08: Phase 15 plan 15-03 completed Web bundle and performance budget harness: lazy PixiJS/SVG/export loading, narrowed Ant Design Vue registration, and reproducible bundle/runtime baseline output.
- 2026-05-08: Phase 15 completed all three plans and satisfies PERF-01 through PERF-05 for the current v2.1 Web Performance Optimization scope.

### Pending Todos

- Optional: connect true Python kicad-happy analyzer later if the environment standardizes on Python 3.10+; Phase 13 currently ships the accepted TypeScript equivalent analyzer.
- Optional: start the next milestone with `$gsd-new-milestone`.

### Blockers/Concerns

- The requirement “all KiCad schematics” must be implemented as full KiCad 6+ `.kicad_sch` coverage over multiple phases, with unknown/future nodes preserved read-only until explicitly supported.
- KiCad visual fidelity and KiCad net semantics are separate gates; both must pass before claiming schematic interop.

## Deferred Items

| Category | Item | Status | Deferred At |
|----------|------|--------|-------------|
| PCB | `.kicad_pcb` board import/render/edit | Future milestone | v2.0 scoping |
| Footprint | `.kicad_mod` footprint geometry import/render/edit | Future milestone | v2.0 scoping |
| Collaboration | Multi-user schematic editing with CRDT/OT | Future milestone | v2.0 scoping |
| Simulation | Full SPICE/ERC replacement | Future milestone | v2.0 scoping |

## Session Continuity

Last session: 2026-05-08T08:03:19.000Z
Stopped at: Phase 15 complete; ready for v2.1 verification or milestone completion
Resume file: .planning/phases/15-performance-optimization-baseline/15-03-SUMMARY.md
