---
phase: 30-pc-release-gate-and-docs
plan: "01"
subsystem: release
tags: [cpp20, release-gate, cli, oracle, ctest, kicad-cli]

requires:
  - phase: 29-schematic-export-matrix
    provides: C++ schematic oracle and KiCad CLI readback gate
provides:
  - local CMake/CTest gate native C++ local release gate
  - C++ frozen fixture matrix report
  - exit code 1/2/3 release smoke samples
affects: [30-02-windows-smoke, 30-04-final-gate, pc-release-docs]

tech-stack:
  added: []
  patterns: [compact release JSON report, C++ CLI fixture matrix, v3 CLI gate separate from v2 Web/Node release matrix]

key-files:
  created:
    - archived JS release matrix helper
  modified:
    - removed Node manifest

key-decisions:
  - "v3.0 native release evidence is exposed as local CMake/CTest gate; the old release:matrix remains historical and unchanged."
  - "The C++ release matrix records compact summaries and artifact/output formats, not full large artifact content."
  - "Current C++ CLI outputFiles may be string paths, so release validation accepts string path entries and verifies directory/file existence."

patterns-established:
  - "Release scripts write validation reports under .planning/validation while keeping generated outputs under cpp/build."
  - "Failure-domain release samples assert process exit and JSON exitCode stay aligned."

requirements-completed: [REL-01]

duration: ~8min
completed: 2026-06-02T13:38:17Z
---

# Phase 30-01: C++ Release Matrix Gate Summary

**The v3.0 local release gate now runs native C++ tests, oracle parity, KiCad schematic readback and a frozen fixture matrix through one `local CMake/CTest gate` command.**

## Performance

- **Duration:** ~8 min
- **Started:** 2026-06-02T13:30:30Z
- **Completed:** 2026-06-02T13:38:17Z
- **Tasks:** 2
- **Files modified:** 2

## Accomplishments

- Added `archived JS release matrix helper` with 21 C++ CLI process cases across `tlp250.kicad_sym`, `4xxx`, `74xGxx`, `video_schlib_VCC.*.dsym` and `MY-STM32/MY-STM32.kicad_sch`.
- Covered success exports plus release smoke samples for exit code `1`, `2` and `3`.
- Added `local CMake/CTest gate` to `removed Node manifest`, chaining `test:cpp`, `oracle:cpp`, schematic KiCad validation and the new C++ matrix.
- Wrote `.planning/validation/cpp-release-matrix-report.json` with top-level `status:"pass"` and 21/21 passing cases.

## Task Commits

Task-level commit splitting was not used because the script and package entry form one local release gate. The plan is committed as one cohesive 30-01 release gate change after verification.

## Files Created/Modified

- `archived JS release matrix helper` - native C++ fixture matrix and compact JSON release report.
- `removed Node manifest` - `local CMake/CTest gate` script for v3.0 local release evidence.

## Decisions Made

- Kept `release:matrix` unchanged because it still represents older v2.2 Web/Node regression coverage; Phase 30 introduces `local CMake/CTest gate` for v3.0 production evidence instead.
- The matrix writes generated artifacts to `cpp/build/phase30-release-matrix` and report metadata to `.planning/validation`, so no generated fixture/test output is staged.
- The script validates current C++ `outputFiles` string paths by checking existence and non-empty directories/files.

## Deviations from Plan

### Auto-fixed Issues

**1. C++ `outputFiles` string-path compatibility**

- **Found during:** Task 30-01-01 first matrix run.
- **Issue:** The script initially assumed `outputFiles` entries were objects with `path`; current C++ CLI returns string path entries for output targets.
- **Fix:** Added string path handling and non-empty directory checks.
- **Files modified:** `archived JS release matrix helper`
- **Verification:** `node archived JS release matrix helper --cpp-cli cpp/build/kicad-symbol-toolkit` passed with 21/21 cases.

---

**Total deviations:** 1 compatibility fix.
**Impact on plan:** No scope expansion; the fix aligns the release gate with the current CLI contract shape.

## Issues Encountered

None after the output path compatibility fix.

## Verification

- `node archived JS release matrix helper --cpp-cli cpp/build/kicad-symbol-toolkit` passed; report status `pass`, 21/21 cases.
- `local CMake/CTest gate` passed: CTest 37/37, oracle top-level `ok:true`, schematic validation `ok`, C++ release matrix `pass`.
- `historical line-count check` passed; `archived JS release matrix helper` is 255 lines.

## User Setup Required

None for local release gate. Windows x64 executable smoke remains Plan 30-02.

## Next Phase Readiness

30-02 can reuse `local CMake/CTest gate` as local evidence and add the Windows-only native exe smoke gate for REL-02/CLI-05 without reintroducing Node SEA as production.

---
*Phase: 30-pc-release-gate-and-docs*
*Completed: 2026-06-02*
