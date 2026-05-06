---
phase: 08-kicad-document-core-unification
plan: 03
subsystem: kicad-document-core
tags: [kicad, document-root, parser, schematic, symbol-library]
requires:
  - phase: 08-01
    provides: Shared KiCad document primitive types
  - phase: 08-02
    provides: Shared KiCad CST helper functions
provides:
  - Shared KiCad document root kind contract for symbol libraries and schematics
  - Symbol parser routing through the shared root validation entrypoint
  - Root contract tests for symbol, schematic, unsupported and multi-root inputs
affects: [phase-09, schematic-parser, kicad-symbol-parser]
tech-stack:
  added: []
  patterns: [layered KiCad document root detection, root-kind-specific parser boundaries]
key-files:
  created: [src/kicad/document.ts]
  modified: [src/kicad/index.ts, src/kicad/parser.ts, tests/kicad-document-core.test.ts]
key-decisions:
  - "parseKicadDocumentRoot 只识别文件根类型，不在 Phase 8 解析 schematic children。"
  - "parseKicadSymbolLibraryCst 保持导出，已有 CST 调用方不受文件入口重构影响。"
patterns-established:
  - "Raw KiCad text first passes through document root detection, then enters file-type-specific parser."
  - "Unsupported root kinds and multiple root expressions fail through SExprParseError."
requirements-completed: [KDOC-01, KDOC-03, KDOC-04]
duration: 6 min
completed: 2026-05-06
---

# Phase 08 Plan 03: KiCad Document Root Contract Summary

**KiCad document root detection for symbol libraries and schematics with symbol parser routed through the shared contract**

## Performance

- **Duration:** 6 min
- **Started:** 2026-05-06T08:27:45Z
- **Completed:** 2026-05-06T08:33:29Z
- **Tasks:** 3
- **Files modified:** 4

## Accomplishments

- 新增 `src/kicad/document.ts`，提供 `KicadDocumentKind`、`KicadDocumentRoot` 和 `parseKicadDocumentRoot(input)`。
- `parseKicadDocumentRoot` 可识别 `kicad_symbol_lib` 与 `kicad_sch`，并对 unsupported root / multiple root 抛出 `SExprParseError`。
- `parseKicadSymbolLibrary(input)` 改用共享 root contract，`parseKicadSymbolLibraryCst(root)` 保持导出和行为边界。
- `tests/kicad-document-core.test.ts` 覆盖 TLP250 symbol fixture 与 `MY-STM32.kicad_sch` schematic fixture 的 root kind 检测。

## Task Commits

Each task was committed atomically:

1. **Task 1: Implement document root detection** - `ece9a29` (feat)
2. **Task 2: Route symbol parser root validation through shared contract** - `7b91da8` (refactor)
3. **Task 3: Add root contract regression tests** - `3f369a3` (test)

**Plan metadata:** pending docs commit

## Files Created/Modified

- `src/kicad/document.ts` - 共享 KiCad 文档根类型识别入口。
- `src/kicad/index.ts` - 导出 document root API。
- `src/kicad/parser.ts` - 文件级 symbol parser 复用共享 root contract。
- `tests/kicad-document-core.test.ts` - 增加 root contract 回归测试。

## Decisions Made

- `kicad_sch` 在 Phase 8 仅做 root kind smoke detection，不解析 schematic 子节点，避免提前扩大 Phase 9 范围。
- symbol parser 继续在自身边界拒绝非 `symbol-library` root，使共享 document contract 和具体文件 parser 职责分离。

## Deviations from Plan

None - plan executed exactly as written.

---

**Total deviations:** 0 auto-fixed.
**Impact on plan:** No symbol behavior regression; Phase 9 can start from a tested schematic root entrypoint.

## Issues Encountered

- Wave 2 前的 key-link 检查在 `parseKicadDocumentRoot` 尚未实现时失败一次；实现 08-03 后复检通过，属于当前计划目标尚未落地导致的预期状态。

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

Phase 8 的 shared document core 已具备 Phase 9 所需基础：共享 primitive、共享 CST helper、root kind contract，以及 symbol parser 无行为退化验证。下一步可规划/执行 Phase 9 的 `.kicad_sch` metadata AST 和 lossless round trip。

---
*Phase: 08-kicad-document-core-unification*
*Completed: 2026-05-06*
