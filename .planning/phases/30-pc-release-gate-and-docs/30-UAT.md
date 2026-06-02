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
  `pnpm run pc:cpp:win-smoke -- --require-windows --exe dist-cpp\kicad-symbol-toolkit-win-x64.exe`
  writes `.planning\validation\windows-cpp-smoke-report.json` with `status:"pass"`,
  `platform.os:"win32"`, `platform.arch:"x64"`, and frozen fixture coverage for
  `tlp250.kicad_sym`, `4xxx`, `74xGxx`, `video_schlib_VCC.*.dsym`, and
  `MY-STM32/MY-STM32.kicad_sch`.
result: blocked
blocked_by: physical-device
reason: Current host is darwin/arm64; local report is status:"skipped", so REL-02 cannot be accepted yet.

### 2. Local C++ Release Gate
expected: |
  `pnpm run release:cpp` passes CTest, C++/TypeScript oracle, KiCad schematic
  readback, and the C++ release fixture matrix.
result: pass
evidence: `.planning/validation/cpp-release-matrix-report.json` status:"pass", 21/21 cases; `.planning/validation/schematic-roundtrip-report.json` status:"pass".

### 3. PC Native Executable Integration Contract
expected: |
  `docs/pc-integration-contract.md` names `kicad-symbol-toolkit-win-x64.exe`
  as the only v3.0 production invocation entry and documents argument arrays,
  stdout JSON, stderr, exit code, output files, `--max-bytes`, diagnostics and rollback.
result: pass

### 4. Dependency Audit And Phase 31 Guard
expected: |
  `cpp/third_party/DEPENDENCIES.md` records candidate versions, licenses, source
  URLs and activation states for CLI11, nlohmann/json, pugixml, GoogleTest and
  CTest; `docs/cpp-release-gate.md` blocks Phase 31 decommission until REL-02
  has Windows x64 pass evidence.
result: pass

## Summary

total: 4
passed: 3
issues: 0
pending: 0
skipped: 0
blocked: 1

## Gaps

None. The outstanding item is a required external Windows x64 verification gate, not an implementation defect.
