---
phase: 08-kicad-document-core-unification
plan: 02
subsystem: kicad-document-core
tags: [kicad, cst, parser, helpers, vitest]
requires:
  - phase: 08-01
    provides: Shared KiCad document primitive types and public entrypoint tests
provides:
  - Shared direct child list, optional boolean, UUID and color CST helpers
  - CST helper regression tests for unknown entries and malformed optional fields
  - Existing symbol parser reuse of shared optional boolean helper
affects: [phase-08, phase-09, kicad-symbol-parser, schematic-parser]
tech-stack:
  added: []
  patterns: [linear direct-child helper scanning, malformed optional fields return undefined or empty parsed values]
key-files:
  created: []
  modified: [src/kicad/cst-utils.ts, src/kicad/parser.ts, tests/kicad-document-core.test.ts]
key-decisions:
  - "共享 CST helper 保持非递归 direct child 扫描，避免 schematic 大文件解析时扩大复杂度。"
  - "optionalBooleanChild 从 parser 私有函数提升到 cst-utils，symbol parser 直接复用共享实现。"
patterns-established:
  - "Optional KiCad helper fields return undefined or empty parsed arrays instead of throwing."
  - "Unknown KiCad child list detection stays explicit through collectUnknownEntries."
requirements-completed: [KDOC-02, KDOC-03, KDOC-04]
duration: 6 min
completed: 2026-05-06
---

# Phase 08 Plan 02: Shared KiCad CST Helpers Summary

**Shared KiCad CST helpers for UUID, color, optional booleans, direct child lookup and unknown entry preservation tests**

## Performance

- **Duration:** 6 min
- **Started:** 2026-05-06T08:21:45Z
- **Completed:** 2026-05-06T08:27:43Z
- **Tasks:** 2
- **Files modified:** 3

## Accomplishments

- `src/kicad/cst-utils.ts` 新增 `directChildLists`、`optionalBooleanChild`、`parseUuid` 和 `parseColor`。
- `parseStroke` 与 `parseFill` 复用 `parseColor`，保持颜色字段解析逻辑集中。
- `tests/kicad-document-core.test.ts` 覆盖 UUID、RGBA color、direct child count、optional boolean、unknown entry head 和 malformed optional field 行为。

## Task Commits

Each task was committed atomically:

1. **Task 1: Add shared CST helper functions** - `67d8593` (feat)
2. **Task 2: Add helper regression tests** - `ba0ce82` (test)

**Plan metadata:** pending docs commit

## Files Created/Modified

- `src/kicad/cst-utils.ts` - 新增共享 CST helper，并复用共享颜色解析。
- `src/kicad/parser.ts` - 移除 parser 私有 `optionalBooleanChild`，改用共享 helper。
- `tests/kicad-document-core.test.ts` - 增加 helper 回归测试。

## Decisions Made

- `directChildLists` 只扫描当前 list 的直接子 list，不做递归搜索，符合 KiCad typed parser 的显式层级解析模型。
- `parseUuid` 和 `parseColor` 支持直接传入目标 list，也支持从父 list 查找对应 direct child，便于 schematic parser 后续复用。

## Deviations from Plan

None - plan executed exactly as written.

---

**Total deviations:** 0 auto-fixed.
**Impact on plan:** No behavior drift; existing symbol parser tests still pass.

## Issues Encountered

- `tests/` 仍由 `.gitignore` 忽略；继续对计划内测试文件使用精确 `git add -f`。

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

08-03 可以在已完成的共享 primitive 与 CST helper 基础上新增 document root contract，并将 `parseKicadSymbolLibrary` 路由到共享 root validation。

---
*Phase: 08-kicad-document-core-unification*
*Completed: 2026-05-06*
