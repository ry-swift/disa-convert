---
phase: 30-pc-release-gate-and-docs
plan: "03"
subsystem: release-docs
tags: [pc-integration, cpp20, release-gate, rollback, windows-x64]

requires:
  - phase: 30-pc-release-gate-and-docs
    provides: native Windows smoke script and runbook
provides:
  - Native exe PC integration contract
  - C++ release gate sign-off guide
  - Rollback rules for blocked native release evidence
affects: [30-04-final-gate, phase-31-decommission, pc-release-docs]

tech-stack:
  added: []
  patterns: [native-exe-only PC docs, release evidence sign-off, rollback without legacy fallback]

key-files:
  created:
    - docs/cpp-release-gate.md
  modified:
    - docs/pc端使用指南.md
    - .gitignore

key-decisions:
  - "PC integration docs now name kicad-symbol-toolkit-win-x64.exe as the only v3.0 shipped invocation entry."
  - "Node/Web/API/WASM paths remain historical context only and are not documented as fallback shipment paths."
  - "2026-06-23 correction: Phase 31 source-tree decommission was later applied early by direct user request on 2026-06-02; REL-02 still requires Windows x64 smoke evidence before release readiness."

patterns-established:
  - "PC docs describe executable + argument array invocation instead of runtime-specific sidecar examples."
  - "Release gate docs separate local C++ evidence from Windows x64 smoke evidence."

requirements-completed: [REL-03]

duration: ~5min
completed: 2026-06-02T13:52:54Z
---

# Phase 30-03: PC Usage Guide And Rollback Summary

**PC-facing documentation now describes the native Windows C++ executable contract, release evidence and rollback rules without reintroducing old Node/Web/API shipment paths.**

## Performance

- **Duration:** ~5 min
- **Started:** 2026-06-02T13:48:55Z
- **Completed:** 2026-06-02T13:52:54Z
- **Tasks:** 2
- **Files modified:** 3

## Accomplishments

- Rewrote `docs/pc端使用指南.md` around `kicad-symbol-toolkit-win-x64.exe` as the only v3.0 shipped invocation entry.
- Documented executable + argument array invocation, supported formats, stdout JSON fields, stderr summary, exit code `0/1/2/3`, `--output` behavior, `--max-bytes`, diagnostics and rollback.
- Added `docs/cpp-release-gate.md` to tie together the local CMake/CTest gate, Windows x64 smoke, report paths and sign-off criteria.
- Added `.gitignore` allow-list for `docs/cpp-release-gate.md` so the planned source document is tracked normally.

## Task Commits

Task-level commit splitting was not used because the two docs form one PC release documentation update. The plan is committed as one cohesive 30-03 docs change after verification.

## Files Created/Modified

- `docs/pc端使用指南.md` - native exe PC integration contract and rollback guidance.
- `docs/cpp-release-gate.md` - C++ release evidence and sign-off guide.
- `.gitignore` - allow-list for the new release gate source document.

## Decisions Made

- Avoided runtime-specific old sidecar examples in the PC contract to keep downstream integration focused on the native exe.
- Removed old runtime fallback from the PC-facing contract; blocked native release evidence means holding release, not shipping Node/Web/API/WASM as a substitute.
- 2026-06-23 correction: Phase 31 deletion status is no longer gated here because the source-tree decommission already happened; release readiness is still gated by REL-02.

## Deviations from Plan

### Auto-fixed Issues

**1. Source doc ignored by default**

- **Found during:** Task 30-03-02.
- **Issue:** `docs/*` ignores new docs unless they are allow-listed.
- **Fix:** Added `!docs/cpp-release-gate.md` to `.gitignore`.
- **Files modified:** `.gitignore`
- **Verification:** `git status --short --untracked-files=all` shows the release gate doc as trackable.

---

**Total deviations:** 1 repository admission fix.
**Impact on plan:** No scope expansion; the fix is required to version the planned release gate document without bypassing `.gitignore`.

## Issues Encountered

None.

## Verification

- Legacy guidance check passed: no `node apps/cli`, `Node / Electron`, `Tauri Sidecar` or English `production` wording remains in `docs/pc端使用指南.md`.
- `rg -n "kicad-symbol-toolkit-win-x64.exe|stdout|stderr|exit code|rollback|--output|--max-bytes" docs/pc端使用指南.md` passed.
- `rg -n "local CMake/CTest gate|Windows smoke runbook|Phase 31|decommission" docs/cpp-release-gate.md` passed.
- `rg -n "kicad-symbol-toolkit-win-x64.exe|stdout|stderr|exit code|rollback|local CMake/CTest gate|Windows smoke runbook" docs/pc端使用指南.md docs/cpp-release-gate.md` passed.
- `historical line-count check` passed.

## User Setup Required

None. Windows evidence collection remains documented in `docs/windows-cpp-release-smoke.md` and `docs/cpp-release-gate.md`.

## Next Phase Readiness

30-04 can perform the dependency audit and final gate review. It should keep REL-02 pending unless a Windows x64 smoke report with `status:"pass"` is available.

---
*Phase: 30-pc-release-gate-and-docs*
*Completed: 2026-06-02*
