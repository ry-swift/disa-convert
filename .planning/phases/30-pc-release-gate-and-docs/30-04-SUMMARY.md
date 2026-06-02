---
phase: 30-pc-release-gate-and-docs
plan: "04"
subsystem: release
tags: [dependency-audit, release-gate, cpp20, windows-x64, evidence]

requires:
  - phase: 30-pc-release-gate-and-docs
    provides: release:cpp, Windows smoke script and PC release docs
provides:
  - Phase 30 dependency audit
  - Final local release gate evidence
  - Human-needed Windows x64 evidence callout
affects: [phase-31-decommission, pc-release-decision]

tech-stack:
  added: []
  patterns: [conservative requirement marking, release evidence without generated reports in git, production dependency deferral]

key-files:
  created: []
  modified:
    - cpp/third_party/DEPENDENCIES.md
    - docs/cpp-release-gate.md
    - .planning/REQUIREMENTS.md

key-decisions:
  - "Phase 30 enables no new C++ production dependency; CLI11, nlohmann/json and pugixml remain candidate-only."
  - "REL-01 and REL-04 are complete after local release:cpp and dependency audit evidence."
  - "REL-02 remains incomplete until a Windows x64 smoke report has status:pass."

patterns-established:
  - "Release summaries record generated validation report status without committing ignored validation artifacts."
  - "Phase completion is not claimed when a required external Windows host gate is still pending."

requirements-completed: [REL-01, REL-04]
requirements-addressed: [REL-02, REL-03]

duration: ~7min
completed: 2026-06-02T13:59:43Z
---

# Phase 30-04: Dependency Audit And Final Gate Summary

**Phase 30 now has complete local release evidence and dependency audit records; Windows x64 smoke remains the only human-needed release gate.**

## Performance

- **Duration:** ~7 min
- **Started:** 2026-06-02T13:53:50Z
- **Completed:** 2026-06-02T13:59:43Z
- **Tasks:** 2
- **Files modified:** 3

## Accomplishments

- Updated `cpp/third_party/DEPENDENCIES.md` with Phase 30 records for CLI11 v2.6.2, nlohmann/json v3.12.0, pugixml v1.15, GoogleTest v1.17.0 candidate/current test pin and CTest.
- Confirmed no new C++ production dependency is enabled in Phase 30; default CMake builds remain offline after local toolchain setup.
- Updated `docs/cpp-release-gate.md` with dependency audit status and current Phase 30 local evidence.
- Ran `pnpm run release:cpp`; local reports show C++ release matrix `status:"pass"` with 21/21 cases and schematic validation `status:"pass"`.
- Marked REL-01 and REL-04 complete. REL-02 remains incomplete because this host is `darwin/arm64` and Windows x64 smoke is still `status:"skipped"`.

## Task Commits

Task-level commit splitting was not used because dependency audit and final gate status must be reviewed together. The plan is committed as one cohesive 30-04 release gate update after verification.

## Files Created/Modified

- `cpp/third_party/DEPENDENCIES.md` - Phase 30 dependency audit and activation boundaries.
- `docs/cpp-release-gate.md` - final local evidence status and Windows pending note.
- `.planning/REQUIREMENTS.md` - REL-01 and REL-04 completion status.

## Decisions Made

- Did not enable CLI11, nlohmann/json or pugixml in production because Phase 30's goal is release gate closure, not behavior-changing dependency migration.
- Kept GoogleTest test-only and optional; current CMake defaults to offline CTest fallback when local GTest is unavailable.
- Did not mark REL-02 complete without a Windows x64 `status:"pass"` report.

## Deviations from Plan

None - plan executed exactly as written. The missing Windows evidence is an explicit plan condition, not an implementation deviation.

## Issues Encountered

- A second `git ls-remote` tag search hit a local proxy connection failure, then was retried with permission. It confirmed the current GoogleTest FetchContent commit is not one of the checked release tags (`v1.14.0`, `v1.15.0`, `v1.15.2`, `v1.16.0`, `v1.17.0`), so the audit records both the current raw commit and the v1.17.0 candidate.
- Windows x64 smoke could not be run on this macOS host; report remains `status:"skipped"`.

## Verification

- `rg -n "CLI11|v2.6.2|nlohmann/json|v3.12.0|pugixml|v1.15|GoogleTest" cpp/third_party/DEPENDENCIES.md` passed.
- `pnpm run release:cpp` passed:
  - CTest 37/37 passed.
  - C++/TypeScript oracle top-level `ok:true`.
  - schematic validation report `status:"pass"`.
  - C++ release matrix report `status:"pass"`, 21/21 cases.
- `pnpm run check:line-count` passed.
- Validation reports are ignored by `.gitignore` and were not staged:
  - `.planning/validation/cpp-release-matrix-report.json`
  - `.planning/validation/schematic-roundtrip-report.json`
  - `.planning/validation/windows-cpp-smoke-report.json`

## Source Checks

- CLI11 v2.6.2 official release: https://github.com/CLIUtils/CLI11/releases/tag/v2.6.2
- nlohmann/json v3.12.0 official release: https://github.com/nlohmann/json/releases/tag/v3.12.0
- pugixml v1.15 official release: https://github.com/zeux/pugixml/releases/tag/v1.15
- GoogleTest v1.17.0 official release: https://github.com/google/googletest/releases/tag/v1.17.0

## User Setup Required

Windows x64 evidence is still required before Phase 30 can be called fully passed:

```powershell
pnpm run pc:cpp:win-smoke -- --require-windows --exe dist-cpp\kicad-symbol-toolkit-win-x64.exe
```

Expected result: `.planning\validation\windows-cpp-smoke-report.json` has `status:"pass"`, `platform.os:"win32"`, `platform.arch:"x64"` and frozen fixture coverage.

## Next Phase Readiness

Phase 31 decommission is not ready yet. Start Phase 31 only after REL-02 is completed with a Windows x64 pass report.

---
*Phase: 30-pc-release-gate-and-docs*
*Completed: 2026-06-02*
