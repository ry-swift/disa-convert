---
phase: 09-schematic-parser-and-lossless-round-trip
plan: 03
subsystem: kicad-schematic-parser
tags: [kicad-sch, connectivity, labels, sheets, schematic-ir, vitest]

requires:
  - phase: 09-schematic-parser-and-lossless-round-trip
    provides: embedded library symbols and schematic symbol instance AST/IR
provides:
  - typed AST/IR for wires, buses, bus entries, junctions, no-connects and labels
  - typed AST/IR for sheets, sheet pins and root sheet instances
  - fixture and synthetic parser coverage for Phase 9 node families
affects: [phase-10-schematic-rendering-pipeline, phase-12-netgraph-connectivity-semantics]

tech-stack:
  added: []
  patterns:
    - direct-child parsing for schematic geometry and hierarchy nodes
    - UUID-first stable IR ids for connectivity and hierarchy nodes
    - synthetic fixture coverage for node families absent from MY-STM32

key-files:
  created: []
  modified:
    - src/kicad/schematic-types.ts
    - src/kicad/schematic-parser.ts
    - src/kicad/schematic-ir.ts
    - tests/kicad-schematic.test.ts

key-decisions:
  - "Connectivity and hierarchy nodes are first-class schematic AST/IR data, not unknown-only preserved nodes."
  - "Phase 9 records geometry and hierarchy identity but does not derive NetGraph semantics or renderer behavior."

patterns-established:
  - "Connectivity nodes use shared parsePts/parseStroke/parseAt/parseUuid helpers."
  - "Root `sheet_instances` and sheet-local `instances` share sheet instance parsing shape."

requirements-completed: [SCH-04, SCH-05]

duration: 8min
completed: 2026-05-06
---

# Phase 09 Plan 03: Connectivity And Hierarchy Parser Summary

**Wires, buses, labels, junctions, sheets, sheet pins and sheet instances are now typed AST/IR data**

## Performance

- **Duration:** 8 min
- **Started:** 2026-05-06T09:21:00Z
- **Completed:** 2026-05-06T09:28:46Z
- **Tasks:** 3
- **Files modified:** 4

## Accomplishments

- `KicadSchematic` 新增 wires、buses、busEntries、junctions、noConnects、labels、globalLabels、hierarchicalLabels、sheets 和 sheetInstances。
- Parser 支持 root direct `wire`、`bus`、`bus_entry`、`junction`、`no_connect`、`label`、`global_label`、`hierarchical_label`、`sheet` 和 `sheet_instances`。
- `SchematicIR` 增加对应数组，并为 UUID 节点生成稳定 IR id。
- MY-STM32 fixture 测试锁定 28 条 wire、6 个 junction、root sheet instance path/page。
- Synthetic schematic 测试补齐 bus、bus_entry、no_connect、labels、sheet 和 sheet pin 覆盖。

## Task Commits

Each task was committed atomically where practical:

1. **Task 1/2: Add connectivity, label, sheet and sheet instance parsing/projection** - `4292980` (feat)
2. **Task 3: Add fixture and synthetic tests for connectivity and hierarchy** - `688d65b` (test)

**Plan metadata:** captured by the docs commit that adds this summary.

## Files Created/Modified

- `src/kicad/schematic-types.ts` - 增加 connectivity、label、sheet AST/IR 类型。
- `src/kicad/schematic-parser.ts` - 增加 connectivity、label、sheet 与 sheet instance parser。
- `src/kicad/schematic-ir.ts` - 增加 connectivity 与 hierarchy IR 投影。
- `tests/kicad-schematic.test.ts` - 增加 fixture 与 synthetic coverage。

## Decisions Made

- 只做文件结构 AST/IR，不在 Phase 9 推导 net 连接语义，避免越界进入 Phase 12。
- 对 main fixture 缺失的 bus、bus_entry、labels 和 sheet pin 使用 synthetic schematic 补齐测试覆盖。
- Sheet instance parser 同时支持 root direct `path` 和 project/path 结构，兼容 root `sheet_instances` 与 sheet-local `instances`。

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 4 - Commit Granularity] Task 1 and Task 2 code committed together**
- **Found during:** Task 2 (sheet, sheet pin and sheet instance parsing)
- **Issue:** Connectivity and sheet support touched the same `KicadSchematic` and `SchematicIR` structural fields; splitting after implementation would have produced an intermediate state with partial required IR shape.
- **Fix:** Kept implementation cohesive in `4292980`, then committed Task 3 tests separately in `688d65b`.
- **Files modified:** `src/kicad/schematic-types.ts`, `src/kicad/schematic-parser.ts`, `src/kicad/schematic-ir.ts`
- **Verification:** `npm run typecheck`, `npm test -- tests/kicad-schematic.test.ts` and `npm test` pass.
- **Committed in:** `4292980`

---

**Total deviations:** 1 documented workflow deviation.
**Impact on plan:** 代码行为与范围符合计划；仅提交粒度低于 GSD 的理想每任务一提交。

## Issues Encountered

- `tests/` 与 `.planning/` 目录仍被 ignore，相关测试和 Summary 按计划精确强制暂存。

## Verification

- `npm run typecheck` - PASS
- `npm test -- tests/kicad-schematic.test.ts` - PASS, 7 tests
- `npm test` - PASS, 7 files / 49 tests

## User Setup Required

None - no external service configuration required.

## Self-Check: PASSED

- Wire、bus、bus entry、junction、no-connect 和 labels 已进入 AST/IR。
- Sheet、sheet pin 和 root sheet instance metadata 已进入 AST/IR。
- Main fixture 与 synthetic fixture 覆盖 Phase 9 计划节点族。
- 未引入 NetGraph 或 renderer 行为。

## Next Phase Readiness

Ready for `09-04`: 添加 source-preserving `.kicad_sch` serializer，并建立 parser/serializer round-trip 测试。

---
*Phase: 09-schematic-parser-and-lossless-round-trip*
*Completed: 2026-05-06*
