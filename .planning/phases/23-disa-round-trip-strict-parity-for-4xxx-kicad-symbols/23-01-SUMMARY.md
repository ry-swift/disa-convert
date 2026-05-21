---
phase: 23-disa-round-trip-strict-parity-for-4xxx-kicad-symbols
plan: "01"
subsystem: testing
tags: [disa, roundtrip, symbol-library, sdk, validation]
requires:
  - phase: 23
    provides: 4xxx.kicad_sym fixture and strict parity execution plan
provides:
  - Focused 4xxx.kicad_sym DISA JSON/XML round-trip regression
  - Machine-readable DISA round-trip parity report script
  - validate:disa-symbol-roundtrip package script
affects: [phase-23, release-matrix, cli-contract]
tech-stack:
  added: []
  patterns: [SDK parse/export round-trip harness, JSON validation report]
key-files:
  created:
    - tests/disa-symbol-roundtrip.test.ts
    - scripts/validate-disa-symbol-roundtrip.mjs
  modified:
    - .gitignore
    - package.json
key-decisions:
  - "DISA round-trip validation reports byte/canonical/semantic gates separately; only blocking diagnostics or semantic changes fail the script."
  - "New Vitest source files are allowed through .gitignore exceptions instead of bypassing ignore rules."
patterns-established:
  - "Round-trip tests reassemble per-symbol DISA artifacts into one SymbolLibraryIR before semantic diffing."
  - "Validation script emits firstDifference so downstream fixes can target the first failed gate."
requirements-completed: [QA-01, QA-04, DIALECT-04, SDK-02]
duration: 24min
completed: 2026-05-21
---

# Phase 23 Plan 01: DISA Round-Trip Baseline Summary

**4xxx KiCad symbol library now has a focused DISA JSON/XML round-trip regression and a machine-readable parity report.**

## Performance

- **Duration:** 24 min
- **Started:** 2026-05-21T13:06:00Z
- **Completed:** 2026-05-21T13:30:43Z
- **Tasks:** 2
- **Files modified:** 4

## Accomplishments

- Added `tests/disa-symbol-roundtrip.test.ts` covering all required routes: DISA JSON/XML back to KiCad native and GSch.
- Added `scripts/validate-disa-symbol-roundtrip.mjs` with `byteEqual`, `canonicalEqual`, `semanticChangeCount`, `diagnostics` and `firstDifference` per route.
- Added `validate:disa-symbol-roundtrip` package script and generated `.planning/validation/disa-symbol-roundtrip-report.json` as the current failure baseline.

## Task Commits

1. **Task 1.1: Add focused 4xxx DISA round-trip parity test** - `ec56346` (test)
2. **Task 1.2: Add machine-readable DISA round-trip validation script** - `16cdfb0` (test)

**Plan metadata:** pending in metadata commit

## Files Created/Modified

- `tests/disa-symbol-roundtrip.test.ts` - Focused 4xxx DISA JSON/XML to KiCad/GSch semantic parity regression.
- `scripts/validate-disa-symbol-roundtrip.mjs` - JSON report generator for byte/canonical/semantic gates.
- `package.json` - Adds `validate:disa-symbol-roundtrip`.
- `.gitignore` - Allows Vitest source files under `tests/` without allowing test artifacts.

## Decisions Made

- Byte and canonical differences are reported as info diagnostics because DISA cannot preserve KiCad CST/source text.
- Semantic differences remain blocking and are the target for Plan 23-02.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Test source was ignored by .gitignore**
- **Found during:** Task 1.1
- **Issue:** New `tests/disa-symbol-roundtrip.test.ts` was ignored by the project `.gitignore`, and project rules prohibit force-adding ignored test files.
- **Fix:** Added explicit `.gitignore` exceptions for Vitest test source while keeping snapshots, coverage and reports ignored.
- **Files modified:** `.gitignore`
- **Verification:** `git check-ignore -v tests/disa-symbol-roundtrip.test.ts || true` no longer blocks the file after the exception.
- **Committed in:** `ec56346`

---

**Total deviations:** 1 auto-fixed (1 blocking)
**Impact on plan:** Required to commit the planned regression test without bypassing repository rules.

## Issues Encountered

- `pnpm test -- tests/disa-symbol-roundtrip.test.ts` currently returns 1. The new round-trip test reports `semanticChangeCount`-equivalent changes in properties, pin display defaults, unit names, text graphics and geometry ordering; the same run also reproduces the known API native export guard failure in `tests/kicad-api.test.ts`.
- `pnpm run validate:disa-symbol-roundtrip -- --input 4xxx.kicad_sym --report .planning/validation/disa-symbol-roundtrip-report.json` writes the report and returns 1 because all four routes currently have `semanticChangeCount: 11417`.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

Plan 23-02 can now use the focused test and JSON report as the repair target. The next gate is to drive every DISA JSON/XML route to `semanticChangeCount: 0` and restore the API native sourceText guard.

## Self-Check: PASSED

The baseline artifacts exist, route names and report fields are present, and the current semantic failures are machine-readable for Plan 23-02.

---
*Phase: 23-disa-round-trip-strict-parity-for-4xxx-kicad-symbols*
*Completed: 2026-05-21*
