---
phase: 09-schematic-parser-and-lossless-round-trip
plan: 02
subsystem: kicad-schematic-parser
tags: [kicad-sch, lib-symbols, symbol-instances, schematic-ir, vitest]

requires:
  - phase: 09-schematic-parser-and-lossless-round-trip
    provides: `.kicad_sch` root parser and initial schematic metadata IR
provides:
  - reusable symbol definition and property CST parser helpers
  - embedded `lib_symbols` parsing through existing Symbol AST logic
  - typed root-level schematic symbol instance AST
  - symbol-aware `SchematicIR` projection
affects: [phase-09, phase-10-schematic-rendering-pipeline, phase-12-netgraph-connectivity-semantics]

tech-stack:
  added: []
  patterns:
    - position-sensitive parsing for `symbol` heads in `.kicad_sch`
    - embedded library symbol reuse through `parseKicadSymbolDefinitionCst`
    - stable schematic instance IR ids based on UUID

key-files:
  created: []
  modified:
    - src/kicad/parser.ts
    - src/kicad/schematic-types.ts
    - src/kicad/schematic-parser.ts
    - src/kicad/schematic-ir.ts
    - tests/kicad-schematic.test.ts

key-decisions:
  - "Root-level schematic `symbol` is parsed as an instance, while `lib_symbols/symbol` is parsed as a reusable symbol definition."
  - "The MY-STM32 fixture currently contains 7 root-level symbol instances; parser and IR preserve all of them."

patterns-established:
  - "Do not duplicate symbol graphics/pin parsing for schematic embedded libraries; reuse exported symbol CST helpers."
  - "Schematic instance IR keeps instance identity separate from library symbol definition identity."

requirements-completed: [SCH-02, SCH-03]

duration: 8min
completed: 2026-05-06
---

# Phase 09 Plan 02: Embedded Symbols And Symbol Instances Summary

**Embedded `lib_symbols` reuse existing Symbol AST/IR while root schematic symbols become independent instance AST/IR entries**

## Performance

- **Duration:** 8 min
- **Started:** 2026-05-06T09:13:00Z
- **Completed:** 2026-05-06T09:20:54Z
- **Tasks:** 3
- **Files modified:** 5

## Accomplishments

- 在 `src/kicad/parser.ts` 导出 `parseKicadSymbolDefinitionCst` 与 `parseKicadPropertyCst`，供 schematic parser 复用。
- `schematic-types.ts` 新增 embedded library symbols、symbol instance、pin UUID、project/path instance 等 typed AST。
- `schematic-parser.ts` 解析 root direct `lib_symbols` 和 root-level `symbol`，并保留 properties、pins、instances、unknownEntries 和 source CST。
- `toSchematicIR` 复用 `toSymbolLibraryIR` 输出 `libSymbols: SymbolIR[]`，并为 symbol instances 生成 `schematic-symbol:${uuid}` 稳定 ID。
- `tests/kicad-schematic.test.ts` 覆盖 5 个 embedded library symbols、7 个 root-level schematic symbol instances、R1 属性、pin UUID 和 project path。

## Task Commits

Each task was committed atomically:

1. **Task 1: Export reusable symbol definition and property parsers** - `20e0dba` (feat)
2. **Task 2: Parse embedded lib_symbols and schematic symbol instances** - `c107184` (feat)
3. **Task 3: Project symbols into Schematic IR and add fixture tests** - `532908e` (feat)

**Plan metadata:** captured by the docs commit that adds this summary.

## Files Created/Modified

- `src/kicad/parser.ts` - 导出 narrow symbol/property CST parser helpers。
- `src/kicad/schematic-types.ts` - 增加 schematic library symbols、instance AST 和 instance IR 类型。
- `src/kicad/schematic-parser.ts` - 解析 embedded `lib_symbols` 与 root-level symbol instances。
- `src/kicad/schematic-ir.ts` - 将 embedded symbols 和 instances 投影到 `SchematicIR`。
- `tests/kicad-schematic.test.ts` - 增加 embedded symbols 与 schematic instances 的 fixture 回归测试。

## Decisions Made

- `lib_symbols` 内的 `symbol` 直接复用 symbol parser，不复制图元、pin 或 property 解析逻辑。
- root-level `symbol` 独立建模为 schematic instance，保留 `libId`、placement、inclusion flags、properties、pin UUID 和 project/path metadata。
- IR 的 instance id 优先使用 UUID，缺失 UUID 时回退到导入顺序，保证后续 renderer/editor 有稳定引用。

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Fixture symbol instance count differed from plan**
- **Found during:** Task 3 (Project symbols into Schematic IR and add fixture tests)
- **Issue:** Plan text expected `schematic.symbols` length `6`, but current `MY-STM32/MY-STM32.kicad_sch` has 7 root-level `symbol` instances: R1, U1, R2, U2, R3, C1 and D1.
- **Fix:** Parser and IR preserve all 7 instances. Tests assert total length `7`, and separately assert the non-`Device:D_Zener` baseline subset has length `6` to keep the plan's original fixture assumption visible.
- **Files modified:** `tests/kicad-schematic.test.ts`
- **Verification:** `npm test -- tests/kicad-schematic.test.ts` and `npm test` pass.
- **Committed in:** `532908e`

---

**Total deviations:** 1 auto-fixed (1 blocking fixture mismatch).
**Impact on plan:** 正确性提升；没有丢弃真实 schematic 实例，后续 Phase 10/12 可看到完整器件实例集合。

## Issues Encountered

- `tests/` 与 `.planning/` 目录被 `.gitignore` 覆盖，本计划相关测试和 Summary 均按 GSD 计划用精确路径强制纳入版本控制。

## Verification

- `npm run typecheck` - PASS
- `npm test -- tests/kicad-symbol.test.ts` - PASS, 7 tests
- `npm test -- tests/kicad-schematic.test.ts` - PASS, 5 tests
- `npm test` - PASS, 7 files / 47 tests

## User Setup Required

None - no external service configuration required.

## Self-Check: PASSED

- Embedded `lib_symbols` 复用现有 symbol parser helper。
- Root schematic symbol instances 与 symbol definitions 已分离建模。
- Instance properties、pin UUID 和 project/path metadata 已进入 AST 与 IR。
- 计划级 verification 命令全部通过。

## Next Phase Readiness

Ready for `09-03`: 在当前 schematic AST/IR 上继续解析 wire、bus、junction、labels、sheets 和 sheet instances。

---
*Phase: 09-schematic-parser-and-lossless-round-trip*
*Completed: 2026-05-06*
