---
phase: 10-schematic-rendering-pipeline
plan: 01
subsystem: schematic-render-layout
tags: [kicad-sch, schematic-ir, layout, viewport, vitest]

requires:
  - phase: 09-schematic-parser-and-lossless-round-trip
    provides: typed `SchematicIR` with symbol instances, connectivity nodes and embedded `SymbolIR`
provides:
  - renderer-neutral schematic layout collection
  - finite schematic bounds and viewport transform helpers
  - fixture-backed regression coverage for `MY-STM32.kicad_sch`
affects: [phase-10, phase-11-schematic-editing-commands, phase-12-netgraph-connectivity-semantics]

tech-stack:
  added: []
  patterns:
    - IR-first renderer-neutral layout
    - KiCad-mm world coordinates with SVG/screen projection helpers
    - finite fallback bounds for partial or empty schematics

key-files:
  created:
    - src/web/render/schematic-layout.ts
    - tests/schematic-layout.test.ts
  modified: []

key-decisions:
  - "`SchematicIR` remains the source of truth; renderer layout stores only projection-ready views and stable ids."
  - "Symbol instance lookup uses embedded `SymbolIR.name` matched against schematic `libId`; missing symbols remain renderable through fallback paths."
  - "SVG world coordinates flip KiCad Y through pure helpers instead of mutating IR coordinates."

patterns-established:
  - "All later schematic renderers should consume `createSchematicLayout` instead of re-walking `SchematicIR` ad hoc."
  - "Bounds helpers ignore malformed non-finite coordinates and fall back to a deterministic `-10..10` viewport."

requirements-completed: [SRND-01, SRND-02]

duration: 8min
completed: 2026-05-06
---

# Phase 10 Plan 01: Schematic Layout Foundation Summary

**建立 SVG 与 PixiJS 共用的原理图布局、bounds 和坐标变换基础。**

## Performance

- **Duration:** 8 min
- **Started:** 2026-05-06T10:01:00Z
- **Completed:** 2026-05-06T10:09:00Z
- **Tasks:** 3
- **Files modified:** 2

## Accomplishments

- 新增 `createSchematicLayout`，收集 symbols、wires、buses、bus entries、junctions、no-connects、labels、sheets 与 sheet instances。
- 新增 `createSchematicBounds`、`createSchematicViewport`、`schematicPointToSvgPoint`、`schematicPointToScreenPoint` 和 `transformSchematicLocalPoint`。
- 对 `MY-STM32/MY-STM32.kicad_sch` 建立布局回归测试，锁定 7 个 symbol instance、28 条 wire 和 6 个 junction 的基础投影数量。
- 增加空原理图 fallback bounds 和 Y 轴翻转测试，保证后续 SVG/PixiJS 的坐标语义一致。

## Task Commits

1. **Task 1-3: Layout, transform helpers and tests** - `3ca58fb` (`feat(10-01)`)

## Files Created/Modified

- `src/web/render/schematic-layout.ts` - renderer-neutral schematic layout、bounds、viewport 和 point transform helper。
- `tests/schematic-layout.test.ts` - fixture-backed counts、finite bounds、fallback bounds 和 SVG transform 测试。

## Decisions Made

- 不把屏幕坐标或 viewport 状态写入 `SchematicIR`。
- Missing embedded symbol 不中断布局；后续 renderer 自己决定 fallback 绘制。
- Bounds 覆盖 symbol instance、connectivity、labels、sheets 和 sheet pins，避免后续各 renderer 重复计算视口。

## Deviations from Plan

None - plan executed as written.

## Verification

- `npm run typecheck` - PASS
- `npm test -- tests/schematic-layout.test.ts` - PASS
- `npm test` - PASS

## User Setup Required

None.

## Self-Check: PASSED

- Layout 不创建 SVG/PixiJS 对象。
- Transform helper 为纯函数。
- Fixture 和 synthetic coverage 均已提交。

## Next Phase Readiness

Ready for Plan 10-02 and 10-03 SVG schematic rendering.

---
*Phase: 10-schematic-rendering-pipeline*
*Completed: 2026-05-06*
