---
phase: 09-schematic-parser-and-lossless-round-trip
plan: 04
subsystem: kicad-schematic-serializer
tags: [kicad-sch, serializer, round-trip, source-preserving, vitest]

requires:
  - phase: 09-schematic-parser-and-lossless-round-trip
    provides: complete schematic AST/IR parser coverage for Phase 9 node families
provides:
  - source-preserving `.kicad_sch` serializer
  - explicit CST formatting path for schematic documents
  - round-trip tests for default preservation, token equivalence and unknown root nodes
affects: [phase-09, phase-11-schematic-editing-commands, phase-13-kicad-round-trip-validation-harness]

tech-stack:
  added: []
  patterns:
    - default source preservation for unedited schematic export
    - explicit format path through `printSExprDocument`
    - token-equivalence testing for formatted round trip

key-files:
  created:
    - src/kicad/schematic-serializer.ts
  modified:
    - src/kicad/index.ts
    - tests/kicad-schematic.test.ts

key-decisions:
  - "Phase 9 serializer preserves unedited source text and intentionally does not implement edit materialization."
  - "Formatted output is validated by S-expression token equivalence, not brittle string formatting equality."

patterns-established:
  - "Schematic serializer mirrors symbol serializer source-preservation policy."
  - "Unknown schematic root nodes must survive parse -> serialize."

requirements-completed: [SCH-01, SCH-02, SCH-03, SCH-04, SCH-05]

duration: 4min
completed: 2026-05-06
---

# Phase 09 Plan 04: Schematic Serializer And Round Trip Summary

**Source-preserving `.kicad_sch` serializer with token-equivalent formatted round-trip tests**

## Performance

- **Duration:** 4 min
- **Started:** 2026-05-06T09:29:00Z
- **Completed:** 2026-05-06T09:33:09Z
- **Tasks:** 3
- **Files modified:** 3

## Accomplishments

- 新增 `serializeKicadSchematic` 与 `serializeKicadSchematicCst`，默认返回未编辑 schematic 的原始 source text。
- `src/kicad/index.ts` 公开导出 schematic serializer。
- 新增默认保源测试：`serializeKicadSchematic(parseKicadSchematic(source)) === source`。
- 新增显式 `{ format: 'kicad' }` 测试，用 token flatten 证明格式化不改变 S-expression token 序列。
- 新增 `future_schematic_token` 测试，证明 root unknown node parse -> serialize 后仍保留。

## Task Commits

Each task was committed atomically where practical:

1. **Task 1: Implement source-preserving schematic serializer** - `b1c7c24` (feat)
2. **Task 2: Add lossless round-trip and unknown node tests** - `b812222` (test)
3. **Task 3: Run full regression and document Phase 9 boundaries** - verified in working tree; boundary comment lives in `b1c7c24`

**Plan metadata:** captured by the docs commit that adds this summary.

## Files Created/Modified

- `src/kicad/schematic-serializer.ts` - schematic source-preserving serializer and explicit CST formatting path。
- `src/kicad/index.ts` - 公开导出 schematic serializer。
- `tests/kicad-schematic.test.ts` - 增加 round-trip、token equivalence 和 unknown node preservation 测试。

## Decisions Made

- 未编辑 `.kicad_sch` 默认保留原始文本；Phase 11 前不做编辑后 AST/CST materialization。
- 显式格式化只使用现有 `printSExprDocument`，避免新增 ad hoc 字符串拼接。
- Phase 9 测试不声明 KiCad CLI 验证，KiCad CLI/kicad-happy validation 保留给 Phase 13。

## Deviations from Plan

None - plan executed exactly as written.

**Total deviations:** 0 auto-fixed.
**Impact on plan:** Phase 9 parser/IR/serializer 闭环完成，未越界实现编辑、渲染、NetGraph 或 KiCad CLI validation。

## Issues Encountered

- `tests/` 与 `.planning/` 目录仍被 ignore，相关测试和 Summary 按计划精确强制暂存。
- 验收中用于确认 `tests/kicad-schematic.test.ts` 不含 `kicad-cli` 的 `rg` 命令返回 1；这是期望结果，表示没有匹配。

## Verification

- `npm run typecheck` - PASS
- `npm test -- tests/kicad-schematic.test.ts` - PASS, 10 tests
- `npm test` - PASS, 7 files / 52 tests
- `tests/kicad-schematic.test.ts` does not contain `kicad-cli` - PASS

## User Setup Required

None - no external service configuration required.

## Self-Check: PASSED

- 默认 serialization 等于源文本。
- 显式 KiCad-style formatting 保持 S-expression token 序列。
- Unknown schematic root nodes survive parse and serialize.
- SCH-01 through SCH-05 均已有 parser/IR/serializer 测试覆盖。

## Next Phase Readiness

Phase 09 complete. Ready for Phase 10 planning/execution: schematic rendering pipeline can consume `SchematicIR` with embedded `SymbolIR`、symbol instances、connectivity、labels and sheet metadata.

---
*Phase: 09-schematic-parser-and-lossless-round-trip*
*Completed: 2026-05-06*
