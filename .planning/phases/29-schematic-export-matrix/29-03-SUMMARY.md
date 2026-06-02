---
phase: 29-schematic-export-matrix
plan: "03"
subsystem: cpp-cli
tags: [cpp20, cli, schematic-command, diagnostics, ctest]

requires:
  - phase: 29-schematic-export-matrix
    provides: 29-02 schematic export_artifacts core
provides:
  - run_schematic_command PC CLI route
  - schematic import/export/convert process gates
  - explicit schematic failure-domain diagnostics
affects: [29-04-oracle-release-gate, phase-30-release-docs]

tech-stack:
  added: []
  patterns: [kind-based CLI routing, schematic-specific argument diagnostics, no compare-source IO for schematic]

key-files:
  created:
    - cpp/src/schematic_command.cpp
    - cpp/tests/schematic_command_test.cpp
  modified:
    - cpp/include/kicad_interop/core_contract.hpp
    - cpp/cli/main.cpp
    - cpp/CMakeLists.txt

key-decisions:
  - "Schematic --compare-source is rejected as an unsupported argument in Phase 29 before compare file IO."
  - "CLI schematic import/export/convert now routes through run_schematic_command instead of Phase 26 scaffold metadata."
  - "Process tests pin exit code domains: parse/export failures exit 1, unsupported compare-source exits 2, IO/path errors exit 3."

patterns-established:
  - "Schematic command route mirrors symbol command result shaping while preserving schematic-specific diagnostics."
  - "CLI main keeps routing narrow and delegates semantic work to command modules to stay under the 400-line cap."

requirements-completed: [SCH-02, SCH-04]

duration: ~15min
completed: 2026-06-02T13:14:37Z
---

# Phase 29-03: CLI Route and Diagnostics Summary

**C++ CLI schematic import/export/convert now uses real schematic semantics with machine-checkable failure domains.**

## Performance

- **Duration:** ~15 min
- **Started:** 2026-06-02T13:00:00Z
- **Completed:** 2026-06-02T13:14:37Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments

- Added `SchematicCommandRequest` and `run_schematic_command` for schematic import/export/convert.
- Replaced schematic Phase 26 scaffold fallback in CLI command routing with a `kind == "schematic"` semantic branch.
- Added core tests for schematic import document JSON, multi-artifact convert and compare-source unsupported diagnostics.
- Added process CTest coverage for schematic JSON convert, native output writing, compare-source unsupported, malformed parse, unsupported export and missing input.

## Task Commits

Task-level commit splitting was not used because the command contract, CLI branch and process tests form one routing unit. The plan is committed as one cohesive 29-03 CLI route change after verification.

## Files Created/Modified

- `cpp/src/schematic_command.cpp` - schematic command route and diagnostic shaping.
- `cpp/tests/schematic_command_test.cpp` - core route coverage.
- `cpp/include/kicad_interop/core_contract.hpp` - `SchematicCommandRequest` and `run_schematic_command` declaration.
- `cpp/cli/main.cpp` - schematic `kind` branch that avoids loading compare-source content.
- `cpp/CMakeLists.txt` - schematic command test target and process CTest gates.

## Decisions Made

- Schematic compare-source is explicitly unsupported until schematic semantic diff support exists; it returns `SCHEMATIC_COMPARE_SOURCE_UNSUPPORTED` with exit code 2.
- Existing `write_artifacts` remains the only filesystem writer for schematic artifacts.
- Missing schematic input continues to use the existing `CLI_IO_ERROR` exit 3 path.

## Deviations from Plan

Task-level commits were collapsed into one verified plan-level commit. Scope stayed limited to planned 29-03 routing, tests and diagnostics.

## Issues Encountered

None. Build, targeted schematic CTest, full CTest and line-count checks passed.

## Verification

- `ctest --test-dir cpp/build --output-on-failure -R "schematic|kicad_symbol_toolkit_.*schematic"` passed: 10/10 tests.
- `cpp/build/kicad-symbol-toolkit convert --input MY-STM32/MY-STM32.kicad_sch --format schematic-ir-json --filename MY-STM32` returned top-level `formatId:"kicad-schematic"` and artifact `formatId:"schematic-ir-json"`.
- `pnpm run test:cpp` passed: 37/37 CTest tests.
- `pnpm run check:line-count` passed: 400-line source limit.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

29-04 can now add C++/TypeScript oracle and release-gate checks against real schematic CLI artifacts rather than metadata scaffold output.

---
*Phase: 29-schematic-export-matrix*
*Completed: 2026-06-02*
