# Phase 30 Pattern Map

**Phase:** 30-pc-release-gate-and-docs
**Mapped:** 2026-06-02

## Existing Patterns To Reuse

| Area | Existing File | Pattern To Reuse |
|------|---------------|------------------|
| C++ CLI process contract | `cpp/cmake/ExpectCliResult.cmake` | Assert exit code, stdout JSON fragments, stderr and output file presence without inspecting full payloads. |
| C++/TS oracle | `scripts/cpp-ts-oracle.mjs` | Run C++ and TypeScript CLIs through JSON summaries; compare stable fields and artifact formats, not full generated text. |
| Schematic release report | `scripts/validate-kicad-schematic-roundtrip.mjs` | Emit `.planning/validation/*.json` with top-level `status`, per-stage pass/fail and fail-closed `--require-*` options. |
| Windows process smoke | `scripts/pc-exe-smoke.mjs` | Use `spawn`, parse stdout JSON, assert stderr/exit code/output files and clean temp directories. The target must change from Node SEA exe to C++ native exe. |
| PC integration docs | `docs/pc-integration-contract.md` | Keep process-level integration guidance, but rewrite production entry from Node sidecar to native exe. |
| Dependency boundary | `cpp/third_party/DEPENDENCIES.md` | Record intended use, license, phase, current boundary and activation rules before enabling third-party code. |

## New Patterns Phase 30 Should Establish

- `release:cpp` is the v3.0 production release gate; old `release:matrix` remains historical until Phase 31 removes non-CLI paths.
- Release validation scripts write compact JSON reports that include stage names, fixture names, command summaries and diagnostics, never full large artifacts.
- Windows-only checks must fail closed when `--require-windows` is set and skip explicitly otherwise.
- PC docs should present `kicad-symbol-toolkit-win-x64.exe` as the only production executable and label TypeScript/Node paths as oracle or rollback-only.
- Dependency audit entries must include source URL, exact version/tag, license and activation state before production linking.

## File Ownership Guidance

- Plan 30-01 owns root release script wiring and C++ release matrix script.
- Plan 30-02 owns Windows native smoke script and Windows runbook.
- Plan 30-03 owns PC integration guide content.
- Plan 30-04 owns dependency audit docs and final gate/checklist.

---
*Phase: 30-pc-release-gate-and-docs*
