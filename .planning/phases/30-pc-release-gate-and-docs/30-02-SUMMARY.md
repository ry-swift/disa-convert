---
phase: 30-pc-release-gate-and-docs
plan: "02"
subsystem: release
tags: [cpp20, windows-x64, release-smoke, cli, pc-integration]

requires:
  - phase: 30-pc-release-gate-and-docs
    provides: local CMake/CTest gate local native C++ gate
provides:
  - Native Windows x64 C++ exe smoke script
  - PC-facing Windows smoke runbook
  - Non-Windows fail-closed behavior for REL-02 evidence
affects: [30-03-pc-docs, 30-04-final-gate, pc-release-docs]

tech-stack:
  added: []
  patterns: [Windows-only release smoke, compact smoke report, native C++ exe evidence path]

key-files:
  created:
    - archived JS Windows smoke helper
    - docs/windows-cpp-release-smoke.md
  modified:
    - removed Node manifest
    - .gitignore

key-decisions:
  - "Windows x64 smoke defaults to dist-cpp/kicad-symbol-toolkit-win-x64.exe and can be overridden by KICAD_SYMBOL_TOOLKIT_EXE or --exe."
  - "Non-Windows hosts write status:skipped unless --require-windows is set, in which case they fail closed."
  - "REL-02 is addressed by this plan but not marked complete until a Windows x64 pass report exists."

patterns-established:
  - "Native exe release smoke records planned coverage even when skipped on non-Windows hosts."
  - "Ignored source docs must be allow-listed in .gitignore rather than force-added."

requirements-completed: []
requirements-addressed: [REL-02]

duration: ~9min
completed: 2026-06-02T13:47:52Z
---

# Phase 30-02: Windows x64 Native Binary Smoke Summary

**The v3.0 release flow now has a native Windows x64 smoke gate for `kicad-symbol-toolkit-win-x64.exe`, with honest skipped/fail-closed behavior outside Windows.**

## Performance

- **Duration:** ~9 min
- **Started:** 2026-06-02T13:39:00Z
- **Completed:** 2026-06-02T13:47:52Z
- **Tasks:** 2
- **Files modified:** 4

## Accomplishments

- Added `archived JS Windows smoke helper`, defaulting to `dist-cpp/kicad-symbol-toolkit-win-x64.exe` with `KICAD_SYMBOL_TOOLKIT_EXE`, `--exe`, `--report` and `--require-windows` controls.
- Planned Windows stages cover help/version, frozen fixtures (`tlp250.kicad_sym`, `4xxx`, `74xGxx`, `video_schlib_VCC.*.dsym`, `MY-STM32/MY-STM32.kicad_sch`) and exit code `1`/`2`/`3` samples.
- Added `Windows smoke runbook` to `removed Node manifest`.
- Added `docs/windows-cpp-release-smoke.md` with Windows CMake Release build, copy/rename, smoke command and evidence review guidance.
- Left `.planning/validation/windows-cpp-smoke-report.json` in `status:"skipped"` on this macOS host after proving `--require-windows` fails closed.

## Task Commits

Task-level commit splitting was not used because the script, package entry, doc allow-list and runbook form one native Windows smoke gate. The plan is committed as one cohesive 30-02 release smoke change after verification.

## Files Created/Modified

- `archived JS Windows smoke helper` - native C++ Windows exe smoke script and compact JSON report writer.
- `docs/windows-cpp-release-smoke.md` - Windows x64 build/smoke/evidence runbook for REL-02.
- `removed Node manifest` - `Windows smoke runbook` script entry.
- `.gitignore` - allow-list for the new PC release source document.

## Decisions Made

- Did not reuse `historical Node SEA smoke helper` target paths because that script validates the old Node SEA artifact, not the v3.0 production C++ exe.
- Kept Windows execution honest: macOS/Linux can validate skipped/fail-closed behavior, but cannot produce a passing REL-02 evidence report.
- Added `.gitignore` allow-list instead of force-adding the doc, preserving the repository's file admission rules.

## Deviations from Plan

### Auto-fixed Issues

**1. Source doc ignored by default**

- **Found during:** Task 30-02-02 (`git status` after adding runbook).
- **Issue:** `docs/*` is ignored except explicit allow-list entries, so the new runbook would not be tracked.
- **Fix:** Added `!docs/windows-cpp-release-smoke.md` to `.gitignore`.
- **Files modified:** `.gitignore`
- **Verification:** `git status --short --untracked-files=all` shows the runbook as trackable.

---

**Total deviations:** 1 repository admission fix.
**Impact on plan:** No scope expansion; the fix is required to version the planned runbook without bypassing `.gitignore`.

## Issues Encountered

No implementation blockers. Actual REL-02 pass evidence remains pending because this session is on `darwin/arm64`, not Windows x64.

## Verification

- `Windows smoke runbook` passed on macOS by writing `status:"skipped"` and exiting `0`.
- `Windows smoke runbook -- --require-windows` failed as expected on macOS with exit `1`.
- `rg -n "kicad-symbol-toolkit-win-x64.exe|Windows smoke runbook|--require-windows" removed Node manifest docs/windows-cpp-release-smoke.md` passed.
- `node --check archived JS Windows smoke helper` passed.
- `historical line-count check` passed; `archived JS Windows smoke helper` is 400 lines.

## User Setup Required

Windows x64 release evidence must be produced on a Windows x64 host:

```powershell
Windows smoke runbook commands
```

## Next Phase Readiness

30-03 can rewrite the PC integration guide around the native exe and link to `docs/windows-cpp-release-smoke.md`. 30-04 must not mark REL-02 complete until the Windows x64 smoke report has `status:"pass"`.

---
*Phase: 30-pc-release-gate-and-docs*
*Completed: 2026-06-02*
