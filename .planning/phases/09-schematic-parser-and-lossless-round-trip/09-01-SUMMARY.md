---
phase: 09-schematic-parser-and-lossless-round-trip
plan: 01
subsystem: kicad-schematic-parser
tags: [kicad-sch, parser, schematic-ir, typescript, vitest]

requires:
  - phase: 08-kicad-document-core-unification
    provides: shared KiCad document root parser, CST helpers and unknown-entry preservation
provides:
  - `.kicad_sch` root metadata typed AST
  - initial `SchematicIR` metadata projection
  - fixture-backed schematic parser tests
affects: [phase-09, phase-10-schematic-rendering-pipeline, schematic-parser]

tech-stack:
  added: []
  patterns:
    - shared `parseKicadDocumentRoot` entry before schematic-specific parsing
    - exact optional property construction through `withOptional`
    - CST-backed source and unknown-entry preservation for future serializer work

key-files:
  created:
    - src/kicad/schematic-types.ts
    - src/kicad/schematic-parser.ts
    - src/kicad/schematic-ir.ts
    - tests/kicad-schematic.test.ts
  modified:
    - src/kicad/index.ts

key-decisions:
  - "Phase 09 first parser slice only parses root metadata and keeps child schematic entities for later typed plans."
  - "Known but not-yet-parsed schematic root sections are excluded from unknownEntries to avoid false future-loss signals."

patterns-established:
  - "Schematic parser entry: raw text -> parseKicadDocumentRoot -> parseKicadSchematicCst."
  - "Schematic IR projection copies supported metadata through withOptional."

requirements-completed: [SCH-01]

duration: 8min
completed: 2026-05-06
---

# Phase 09 Plan 01: Schematic Root Parser And Metadata AST Summary

**`.kicad_sch` 根元数据解析、初始 Schematic IR 投影和 MY-STM32 fixture 回归测试**

## Performance

- **Duration:** 8 min
- **Started:** 2026-05-06T09:04:00Z
- **Completed:** 2026-05-06T09:12:01Z
- **Tasks:** 3
- **Files modified:** 5

## Accomplishments

- 新增 `KicadSchematic`、`SchematicMetadataIR` 和 `SchematicIR` 类型，保留 root `source: SExprList` 与 `unknownEntries`。
- 新增 `parseKicadSchematic` / `parseKicadSchematicCst`，所有原始 `.kicad_sch` 文本先进入共享 `parseKicadDocumentRoot`。
- 新增 `toSchematicIR`，将版本、生成器、UUID、纸张和 embedded fonts 根元数据投影到初始 IR。
- 新增 `MY-STM32/MY-STM32.kicad_sch` fixture 测试，锁定 root metadata、IR 投影和非 schematic 根错误处理。

## Task Commits

Each task was committed atomically:

1. **Task 1: Add schematic root AST and IR types** - `8639c64` (feat)
2. **Task 2: Implement schematic root metadata parser and initial IR projection** - `ee9418b` (feat)
3. **Task 3: Add root metadata fixture tests** - `8dc0105` (test)

**Plan metadata:** captured by the docs commit that adds this summary.

## Files Created/Modified

- `src/kicad/schematic-types.ts` - 定义 schematic 根 AST 与初始 IR 元数据类型。
- `src/kicad/schematic-parser.ts` - 解析 `.kicad_sch` 根元数据并保留源 CST。
- `src/kicad/schematic-ir.ts` - 将 schematic AST 元数据投影为 `SchematicIR`。
- `src/kicad/index.ts` - 公开导出 schematic parser、IR 和类型模块。
- `tests/kicad-schematic.test.ts` - 增加 MY-STM32 fixture 的 schematic 根解析回归测试。

## Decisions Made

- 第一片 parser 只识别 root metadata，不提前实现 `lib_symbols`、root `symbol` 或 connectivity 节点，避免 Phase 09 后续计划边界混乱。
- `lib_symbols`、`symbol`、`wire`、`label`、`sheet_instances` 等已知后续节点加入 known heads，使第一片不会把计划内后续能力误报为 unknown root entries。

## Deviations from Plan

None - plan executed exactly as written.

**Total deviations:** 0 auto-fixed.
**Impact on plan:** 无额外范围扩张；现有 symbol parser、serializer 和 Web 测试保持通过。

## Issues Encountered

None.

## Verification

- `npm run typecheck` - PASS
- `npm test -- tests/kicad-schematic.test.ts` - PASS, 3 tests
- `npm test` - PASS, 7 files / 45 tests

## User Setup Required

None - no external service configuration required.

## Self-Check: PASSED

- 所有 task acceptance criteria 已逐项验证。
- 计划级 verification 命令全部通过。
- `SCH-01` 已由 root metadata import、paper 和 embedded fonts 字段覆盖。

## Next Phase Readiness

Ready for `09-02`: 继续在同一 schematic parser 上解析 embedded `lib_symbols` 与 root-level schematic symbol instances，并将它们投影进 `SchematicIR`。

---
*Phase: 09-schematic-parser-and-lossless-round-trip*
*Completed: 2026-05-06*
