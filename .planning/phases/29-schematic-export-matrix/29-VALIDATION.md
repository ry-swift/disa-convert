---
phase: 29
slug: schematic-export-matrix
status: draft
nyquist_compliant: true
wave_0_complete: false
created: 2026-06-02
---

# Phase 29 — Validation Strategy

> Per-phase validation contract for C++ schematic AST/IR, source-preserving export, CLI diagnostics, and oracle parity.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | CTest with optional GoogleTest; fallback custom `main()` tests remain supported. |
| **Config file** | `cpp/CMakeLists.txt`; dependency helper `cpp/cmake/KicadInteropDependencies.cmake`. |
| **Quick run command** | `pnpm run test:cpp` |
| **Full suite command** | `pnpm run test:cpp && pnpm run oracle:cpp && pnpm run validate:schematic -- --require-kicad-cli` |
| **Estimated runtime** | ~60-120 seconds locally, excluding first-time configure/build. |

---

## Sampling Rate

- **After every task commit:** Run `pnpm run test:cpp` or the narrowest equivalent CTest target after rebuilding.
- **After every plan wave:** Run `ctest --test-dir cpp/build --output-on-failure`, plus any schematic-specific CLI process tests added in that wave.
- **Before `$gsd-verify-work`:** Run `pnpm run test:cpp && pnpm run oracle:cpp && pnpm run validate:schematic -- --require-kicad-cli`.
- **Max feedback latency:** 120 seconds for normal task-level checks; longer only when KiCad CLI golden validation is explicitly part of the gate.

---

## Per-Task Verification Map

| Task ID | Plan | Wave | Requirement | Threat Ref | Secure Behavior | Test Type | Automated Command | File Exists | Status |
|---------|------|------|-------------|------------|-----------------|-----------|-------------------|-------------|--------|
| 29-01-01 | 01 | 1 | SCH-01, SCH-03 | T-29-01, T-29-02 | DTOs and tests preserve root source text, root `SExprNode source_node`, unknown CST and supported schematic collections before exporter work begins. | unit | `pnpm run build:cpp` | No, Wave 0 adds `cpp/tests/schematic_test.cpp` | pending |
| 29-01-02 | 01 | 1 | SCH-01, SCH-03 | T-29-01, T-29-02 | Parser rejects wrong roots, retains unknown entries, copies root CST, and reuses symbol AST/IR for embedded `lib_symbols`. | unit | `pnpm run test:cpp` | No, Wave 0 adds `cpp/src/schematic_parser.cpp` | pending |
| 29-01-03 | 01 | 1 | SCH-01, SCH-03 | T-29-03 | IR projection and inspect metrics are semantic, fixture-backed and no longer emit Phase 26 scaffold warnings after successful schematic parse. | unit/process | `pnpm run test:cpp` | No, Wave 0 adds `cpp/src/schematic_ir.cpp` and metrics assertions | pending |
| 29-02-01 | 02 | 2 | SCH-02, SCH-03 | T-29-04 | `schematic-ir-json` is a whitelist projection and does not leak `source_text`, `sourceText`, `span`, `unknownEntries`, raw CST or token arrays. | unit | `pnpm run test:cpp` | No, Wave 0 adds `cpp/tests/schematic_export_test.cpp` | pending |
| 29-02-02 | 02 | 2 | SCH-02, SCH-03 | T-29-05, T-29-06 | Native `kicad-schematic` export preserves original source/CST, uses `source_node` only as fallback, reparses output and blocks supported-summary mismatch. | unit/process | `ctest --test-dir cpp/build --output-on-failure -R schematic` | No, Wave 0 adds `cpp/src/schematic_exporter.cpp` | pending |
| 29-03-01 | 03 | 3 | SCH-02, SCH-04 | T-29-07, T-29-08, T-29-09 | Core command route emits exact PC-contract diagnostics and rejects schematic `--compare-source` before reading compare input or writing artifacts. | unit/process | `pnpm run test:cpp` | No, Wave 0 adds `cpp/tests/schematic_command_test.cpp` | pending |
| 29-03-02 | 03 | 3 | SCH-02, SCH-04 | T-29-08, T-29-09, T-29-10 | CLI routes schematic import/export/convert through real C++ semantics, preserves exit code 1/2/3 split, and reuses existing safe artifact writer. | process | `ctest --test-dir cpp/build --output-on-failure -R "schematic|kicad_symbol_toolkit_.*schematic"` | No, Wave 0 adds process CTest entries | pending |
| 29-04-01 | 04 | 4 | SCH-01, SCH-02, SCH-03, SCH-04 | T-29-11, T-29-13 | C++/TypeScript oracle compares schematic inspect/export/convert contract summaries without dumping full schematic artifact content. | integration | `pnpm run oracle:cpp` | Existing `scripts/cpp-ts-oracle.mjs` needs Phase 29 expansion | pending |
| 29-04-02 | 04 | 4 | SCH-02, SCH-04 | T-29-12, T-29-14 | KiCad CLI validation reads the C++ exported MY-STM32 schematic and fails the report when required external validation is missing or failing. | integration | `pnpm run validate:schematic -- --require-kicad-cli` | Existing `scripts/validate-kicad-schematic-roundtrip.mjs` needs C++ stage | pending |

*Status: pending · green · red · flaky*

---

## Wave 0 Requirements

- [ ] `cpp/include/kicad_interop/schematic.hpp` — C++ AST/IR DTOs for SCH-01 and SCH-03.
- [ ] `cpp/src/schematic_parser.cpp` — CST to typed schematic AST.
- [ ] `cpp/src/schematic_ir.cpp` — schematic AST to `SchematicIR`.
- [ ] `cpp/src/schematic_json.cpp` — `schematic-ir-json` whitelist writer.
- [ ] `cpp/src/schematic_exporter.cpp` — `kicad-schematic` and `schematic-ir-json` artifacts.
- [ ] `cpp/src/schematic_command.cpp` — CLI route, diagnostics, metrics, and command result shaping.
- [ ] `cpp/tests/schematic_test.cpp` — AST/IR coverage for MY-STM32 and synthetic schematic nodes.
- [ ] `cpp/tests/schematic_export_test.cpp` — source-preserving native export and JSON projection coverage.
- [ ] `cpp/tests/schematic_command_test.cpp` — CLI command route and failure-domain coverage.
- [ ] `cpp/CMakeLists.txt` — schematic source files, tests, fixture paths, and process CTest entries.
- [ ] `scripts/cpp-ts-oracle.mjs` — schematic matrix expansion once C++ schematic artifacts are real.

---

## Manual-Only Verifications

| Behavior | Requirement | Why Manual | Test Instructions |
|----------|-------------|------------|-------------------|
| Windows x64 single exe smoke | SCH-02, SCH-04 | The current workspace is macOS; Windows release smoke remains a target-environment check. | Defer to Phase 30 release matrix after Phase 29 C++ schematic parity passes locally. |

---

## Validation Sign-Off

- [x] All tasks have automated verification or Wave 0 dependencies.
- [x] Sampling continuity avoids three consecutive tasks without automated verification.
- [x] Wave 0 covers all missing references from `29-RESEARCH.md`.
- [x] No watch-mode flags are used in validation commands.
- [x] Feedback latency target is below 120 seconds for normal task-level checks.
- [x] `nyquist_compliant: true` is set in frontmatter.

**Approval:** approved 2026-06-02 for planning; execution must turn pending rows green before `$gsd-verify-work`.
