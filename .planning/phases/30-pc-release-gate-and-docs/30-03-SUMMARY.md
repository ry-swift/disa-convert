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
  - Rollback rules before Phase 31 decommission
affects: [30-04-final-gate, phase-31-decommission, pc-release-docs]

tech-stack:
  added: []
  patterns: [native-exe-only PC docs, release evidence sign-off, rollback without legacy fallback]

key-files:
  created:
    - docs/cpp-release-gate.md
  modified:
    - docs/pc-integration-contract.md
    - .gitignore

key-decisions:
  - "PC integration docs now name kicad-symbol-toolkit-win-x64.exe as the only v3.0 shipped invocation entry."
  - "Node/Web/API/WASM paths remain oracle or historical context only and are not documented as fallback shipment paths."
  - "Phase 31 decommission starts only after release:cpp, Windows x64 smoke, PC docs and dependency audit pass."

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

- Rewrote `docs/pc-integration-contract.md` around `kicad-symbol-toolkit-win-x64.exe` as the only v3.0 shipped invocation entry.
- Documented executable + argument array invocation, supported formats, stdout JSON fields, stderr summary, exit code `0/1/2/3`, `--output` behavior, `--max-bytes`, diagnostics and rollback.
- Added `docs/cpp-release-gate.md` to tie together `release:cpp`, Windows x64 smoke, report paths, sign-off criteria and Phase 31 decommission readiness.
- Added `.gitignore` allow-list for `docs/cpp-release-gate.md` so the planned source document is tracked normally.

## Task Commits

Task-level commit splitting was not used because the two docs form one PC release documentation update. The plan is committed as one cohesive 30-03 docs change after verification.

## Files Created/Modified

- `docs/pc-integration-contract.md` - native exe PC integration contract and rollback guidance.
- `docs/cpp-release-gate.md` - C++ release evidence and sign-off guide.
- `.gitignore` - allow-list for the new release gate source document.

## Decisions Made

- Avoided runtime-specific old sidecar examples in the PC contract to keep downstream integration focused on the native exe.
- Kept TypeScript oracle in rollback guidance only as a diagnostic comparison tool before Phase 31, not as a shipment fallback.
- Explicitly tied Phase 31 decommission to Phase 30 passing all local, Windows, docs and dependency gates.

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

- Legacy guidance check passed: no `node apps/cli`, `Node / Electron`, `Tauri Sidecar` or English `production` wording remains in `docs/pc-integration-contract.md`.
- `rg -n "kicad-symbol-toolkit-win-x64.exe|stdout|stderr|exit code|rollback|--output|--max-bytes" docs/pc-integration-contract.md` passed.
- `rg -n "release:cpp|pc:cpp:win-smoke|Phase 31|decommission" docs/cpp-release-gate.md` passed.
- `rg -n "kicad-symbol-toolkit-win-x64.exe|stdout|stderr|exit code|rollback|release:cpp|pc:cpp:win-smoke" docs/pc-integration-contract.md docs/cpp-release-gate.md` passed.
- `pnpm run check:line-count` passed.

## User Setup Required

None. Windows evidence collection remains documented in `docs/windows-cpp-release-smoke.md` and `docs/cpp-release-gate.md`.

## Next Phase Readiness

30-04 can perform the dependency audit and final gate review. It should keep REL-02 pending unless a Windows x64 smoke report with `status:"pass"` is available.

---
*Phase: 30-pc-release-gate-and-docs*
*Completed: 2026-06-02*
