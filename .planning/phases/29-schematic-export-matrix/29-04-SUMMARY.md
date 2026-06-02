---
phase: 29-schematic-export-matrix
plan: "04"
subsystem: verification
tags: [cpp20, oracle, schematic, kicad-cli, release-gate]

requires:
  - phase: 29-schematic-export-matrix
    provides: 29-03 schematic CLI route and diagnostics
provides:
  - schematicMatrix C++/TypeScript oracle cases
  - C++ exported MY-STM32 KiCad CLI readability gate
  - final Phase 29 verification command
affects: [gsd-verify-work, phase-30-release-gate, phase-30-pc-docs]

tech-stack:
  added: []
  patterns: [migration oracle only, generated schematic KiCad CLI readback, pass/fail release report stage]

key-files:
  created:
    - .planning/phases/29-schematic-export-matrix/29-04-SUMMARY.md
  modified:
    - scripts/cpp-ts-oracle.mjs
    - scripts/validate-kicad-schematic-roundtrip.mjs

key-decisions:
  - "TypeScript remains a migration oracle only; Phase 29 production behavior is still the C++ CLI route."
  - "Schematic oracle parity compares stable contract fields and schematic metrics, not TypeScript-only embedded symbol definition count."
  - "C++ native schematic export is release-gated by writing phase29-MY-STM32.kicad_sch and asking KiCad CLI 10.0.1 to read/export it."

patterns-established:
  - "Oracle summaries expose metrics and artifact formats without dumping full schematic artifact payloads."
  - "Validation stages fail closed under --require-kicad-cli when either C++ export or KiCad CLI readback is unavailable."

requirements-completed: [SCH-01, SCH-02, SCH-03, SCH-04]

duration: ~8min
completed: 2026-06-02T13:21:39Z
---

# Phase 29-04: Oracle and Release Gate Summary

**Phase 29 schematic parity is now covered by CTest, C++/TypeScript oracle comparison and KiCad CLI readback of a C++ exported native schematic.**

## Performance

- **Duration:** ~8 min
- **Started:** 2026-06-02T13:15:00Z
- **Completed:** 2026-06-02T13:21:39Z
- **Tasks:** 2
- **Files modified:** 2 scripts plus this summary

## Accomplishments

- Added `schematicMatrix` to `scripts/cpp-ts-oracle.mjs` for MY-STM32 inspect, `schematic-ir-json` convert and `kicad-schematic` convert.
- Extended oracle comparison to include schematic `ok`, `exitCode`, `formatId`, `kind`, blocking diagnostics, `schematicSymbolInstanceCount`, `connectionNodeCount` and artifact formats.
- Added `--cpp-cli` to the schematic roundtrip validator and a `cpp-schematic-export` stage that exports `phase29-MY-STM32.kicad_sch` through the C++ CLI, then validates it with KiCad CLI.
- Confirmed `.planning/validation/schematic-roundtrip-report.json` has top-level `status:"pass"` and a passing `cpp-schematic-export` stage.

## Task Commits

Task-level commit splitting was not used because the two planned tasks form one final release-gate change. The plan is committed as one cohesive 29-04 oracle and validation gate update after verification.

## Files Created/Modified

- `scripts/cpp-ts-oracle.mjs` - C++/TypeScript schematic oracle matrix and schematic metric summaries.
- `scripts/validate-kicad-schematic-roundtrip.mjs` - C++ native schematic export readback stage and `--cpp-cli` option.
- `.planning/phases/29-schematic-export-matrix/29-04-SUMMARY.md` - GSD completion record for the final Phase 29 plan.

## Decisions Made

- Oracle parity intentionally does not compare TypeScript-only schematic embedded `symbolDefinitionCount`; Phase 29 C++ contract metric coverage is the schematic instance count and connection node count.
- The C++ validation output lives under `cpp/build/phase29-validate`, keeping generated native schematic and SVG artifacts out of source-controlled fixture paths.
- The validator now accepts a pnpm-style `--` separator so the documented command `pnpm run validate:schematic -- --require-kicad-cli` reaches the script unchanged.

## Deviations from Plan

### Auto-fixed Issues

**1. Argument separator handling in validation script**

- **Found during:** Task 29-04-02 verification.
- **Issue:** The documented command passes a literal `--` through pnpm, and the script previously treated it as an unknown option.
- **Fix:** `parseArgs` now ignores the separator while continuing to parse the following documented flags.
- **Files modified:** `scripts/validate-kicad-schematic-roundtrip.mjs`
- **Verification:** `pnpm run validate:schematic -- --require-kicad-cli` passes and writes a pass report.

---

**Total deviations:** 1 auto-fixed validation CLI compatibility issue.
**Impact on plan:** No scope expansion; the fix is required for the plan's documented final gate command.

## Issues Encountered

None beyond the planned command separator compatibility fix. KiCad CLI was available at `/Users/renyuxiao/.local/bin/kicad-cli` and reported version `10.0.1`.

## Verification

- `rg -n "schematicMatrix|compareSchematicMatrixCase|compareSchematicMetrics|schematicSymbolInstanceCount|connectionNodeCount" scripts/cpp-ts-oracle.mjs` confirmed oracle expansion.
- `rg -n "cpp-cli|cpp-schematic-export|phase29-MY-STM32\\.kicad_sch|kicad-symbol-toolkit" scripts/validate-kicad-schematic-roundtrip.mjs` confirmed C++ validation wiring.
- `pnpm run test:cpp && pnpm run oracle:cpp && pnpm run validate:schematic -- --require-kicad-cli` passed. CTest reported 37/37 tests passing, oracle reported top-level `ok: true` with non-empty `schematicMatrix`, and schematic validation reported `ok`.
- `pnpm run check:line-count` passed the 400-line source limit.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

Phase 29 is ready for GSD phase verification. Phase 30 can use the final gate as evidence for PC release docs and Windows x64 release smoke planning while keeping TypeScript/Web/API code as oracle or historical context until the Phase 30 release gate passes.

---
*Phase: 29-schematic-export-matrix*
*Completed: 2026-06-02*
