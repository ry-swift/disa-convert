---
phase: 10-schematic-rendering-pipeline
plan: 02
subsystem: schematic-svg-symbol-projection
tags: [kicad-sch, svg, symbol-ir, renderer, vitest]

requires:
  - phase: 10-schematic-rendering-pipeline
    plan: 01
    provides: shared schematic layout and coordinate transforms
provides:
  - `renderSchematicToSvg(ir)` root renderer
  - embedded `SymbolIR` reuse for schematic symbol instances
  - deterministic symbol instance SVG groups with stable KiCad ids
affects: [phase-10, phase-13-kicad-round-trip-validation-harness]

tech-stack:
  added: []
  patterns:
    - narrow symbol SVG element projection helper
    - schematic instance transform composed before SVG Y flip
    - deterministic SVG data attributes for traceability

key-files:
  created:
    - src/web/render/svg-schematic-renderer.ts
    - tests/svg-schematic-renderer.test.ts
  modified:
    - src/web/render/svg-symbol-renderer.ts

key-decisions:
  - "`renderSymbolLibraryToSvg` remains the public standalone symbol renderer; schematic SVG uses a narrower `renderSymbolToSvgElements` helper."
  - "Schematic symbol instances expose `data-kicad-kind`, `data-kicad-id` and `data-lib-id` for downstream selection and diffing."
  - "Missing embedded symbols render a deterministic fallback instead of blanking the whole schematic."

patterns-established:
  - "Renderer reuse happens at Symbol IR element projection level, not by embedding KiCad CLI SVG output."
  - "Schematic SVG root marks `data-kicad-renderer=\"schematic-ir-svg\"` for regression tests and diagnostics."

requirements-completed: [SRND-01, SRND-02]

duration: 14min
completed: 2026-05-06
---

# Phase 10 Plan 02: Schematic SVG Symbol Projection Summary

**复用既有 Symbol IR SVG 绘制逻辑，将原理图中的 symbol instance 投影到 SVG。**

## Performance

- **Duration:** 14 min
- **Started:** 2026-05-06T10:09:00Z
- **Completed:** 2026-05-06T10:23:00Z
- **Tasks:** 3
- **Files modified:** 3

## Accomplishments

- 在 `svg-symbol-renderer.ts` 中新增 `SvgPointTransform` 与 `renderSymbolToSvgElements`，复用已有图元、pin 和 property 绘制路径。
- 新增 `renderSchematicToSvg(ir)`，生成 `schematic-ir-svg` 根节点和 `symbols` layer。
- 对每个 schematic symbol instance 输出稳定 id、lib id 和 embedded symbol body SVG。
- 增加 `MY-STM32.kicad_sch` fixture 测试，验证 SVG root、symbols layer、`Device:R` 和首个 symbol instance id。

## Task Commits

1. **Task 1-3: Symbol element projection, schematic SVG scaffold and tests** - `7fca4ca` (`feat(10-02)`)

## Files Created/Modified

- `src/web/render/svg-symbol-renderer.ts` - 新增可复用的 symbol element SVG 投影 helper。
- `src/web/render/svg-schematic-renderer.ts` - 新增 schematic SVG renderer root 与 symbol instance layer。
- `tests/svg-schematic-renderer.test.ts` - 新增 fixture-backed deterministic SVG 测试。

## Decisions Made

- 不改变既有 `renderSymbolLibraryToSvg` 行为，降低符号渲染回归风险。
- 以 `SchematicIR.id` 作为 SVG trace identity，不使用显示文本或 lib id 充当稳定身份。
- SVG output 先满足 deterministic 和可测试，再逐步扩展 KiCad-like primitive family。

## Deviations from Plan

Plan 10-02 与 10-03 的 SVG renderer 代码在同一个提交中落地，原因是 primitive 渲染与 escaping 测试共用同一个新文件和 fixture harness；GSD Summary 仍按计划边界分别记录。

## Verification

- `npm run typecheck` - PASS
- `npm test -- tests/svg-symbol-renderer.test.ts tests/svg-schematic-renderer.test.ts` - PASS
- `npm test` - PASS

## User Setup Required

None.

## Self-Check: PASSED

- Existing symbol SVG renderer tests remain green.
- Schematic SVG output is deterministic.
- Symbol instance ids and lib ids are visible in SVG output.

## Next Phase Readiness

Ready for Plan 10-03 primitive rendering and SVG escaping hardening.

---
*Phase: 10-schematic-rendering-pipeline*
*Completed: 2026-05-06*
