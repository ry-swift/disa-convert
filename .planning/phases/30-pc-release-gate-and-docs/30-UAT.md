---
status: partial
phase: 30-pc-release-gate-and-docs
source:
  - 30-01-SUMMARY.md
  - 30-02-SUMMARY.md
  - 30-03-SUMMARY.md
  - 30-04-SUMMARY.md
started: 2026-06-02T14:04:53Z
updated: 2026-06-02T14:04:53Z
---

## Current Test

[testing paused - Windows x64 smoke evidence required]

## Tests

### 1. Windows x64 Native Executable Smoke
expected: |
  On a Windows x64 host, running
  `Windows smoke runbook commands`
  writes `.planning\validation\windows-cpp-smoke-report.json` with `status:"pass"`,
  `platform.os:"win32"`, `platform.arch:"x64"`, and frozen fixture coverage for
  `tlp250.kicad_sym`, `4xxx`, `74xGxx`, `video_schlib_VCC.*.dsym`, and
  `MY-STM32/MY-STM32.kicad_sch`.
result: blocked
blocked_by: physical-device
reason: Current host is darwin/arm64; local report is status:"skipped", so REL-02 cannot be accepted yet.

### 2. Local C++ Release Gate
expected: |
  CMake configure/build and CTest pass for the current C++ CLI tree:
  `cmake -S cpp -B cpp/build`,
  `cmake --build cpp/build`,
  `ctest --test-dir cpp/build --output-on-failure`.
result: pass
evidence: Current release evidence is the CMake/CTest result for the C++ tree. Historical validation JSON files are not required release inputs.

### 3. PC Native Executable Integration Contract
expected: |
  `docs/pc端使用指南.md` names `kicad-symbol-toolkit-win-x64.exe`
  as the only v3.0 production invocation entry and documents argument arrays,
  stdout JSON, stderr, exit code, output files, `--max-bytes`, diagnostics and rollback.
result: pass

### 4. Dependency Audit And Phase 31 Guard
expected: |
  `cpp/third_party/DEPENDENCIES.md` records candidate versions, licenses, source
  URLs and activation states for CLI11, nlohmann/json, pugixml, GoogleTest and
  CTest; `docs/cpp-release-gate.md` keeps REL-02 pending until a Windows x64
  smoke report has pass evidence.
result: pass

## Summary

total: 4
passed: 3
issues: 0
pending: 0
skipped: 0
blocked: 1

## Gaps

None. The outstanding item is a required external Windows x64 verification gate, not an implementation defect. Phase 31 source-tree decommission was later completed early by direct user request on 2026-06-02; that does not satisfy REL-02.
