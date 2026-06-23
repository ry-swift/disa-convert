# Phase 30 Pattern Map

**Phase:** 30-pc-release-gate-and-docs
**Mapped:** 2026-06-02

## Existing Patterns To Reuse

| Area | Existing File | Pattern To Reuse |
|------|---------------|------------------|
| C++ CLI process contract | `cpp/cmake/ExpectCliResult.cmake` | Assert exit code, stdout JSON fragments, stderr and output file presence without inspecting full payloads. |
| Current C++ release gate | CMake + CTest | Re-run `cmake -S cpp -B cpp/build`, `cmake --build cpp/build`, and `ctest --test-dir cpp/build --output-on-failure`; do not rely on removed JS helper scripts. |
| Release evidence reports | `.planning/validation/*.json` | Keep generated evidence compact and ignored unless explicitly required as source evidence. Treat older JS-generated reports as historical snapshots, not current entrypoints. |
| Windows process smoke | `docs/windows-cpp-release-smoke.md` | Run the documented native C++ executable smoke on a real Windows x64 host; macOS/Linux cannot satisfy REL-02. |
| PC integration docs | `docs/pc端使用指南.md` | Keep process-level integration guidance, but rewrite production entry from Node sidecar to native exe. |
| Dependency boundary | `cpp/third_party/DEPENDENCIES.md` | Record intended use, license, phase, current boundary and activation rules before enabling third-party code. |

## New Patterns Phase 30 Should Establish

- The local CMake/CTest gate is the v3.0 production release gate; older JS/Node release helpers are historical and are no longer present in the active tree.
- Release validation reports should include stage names, fixture names, command summaries and diagnostics, never full large artifacts.
- Windows-only checks must be run from the documented Windows x64 runbook; skipped macOS/Linux reports do not satisfy REL-02.
- PC docs should present `kicad-symbol-toolkit-win-x64.exe` as the only production executable. TypeScript/Node/Web/API/WASM paths are historical context only, not oracle or rollback production paths.
- DFOO/footprint may remain internal C++ capability and regression coverage, but must not appear in the v3.0 PC public support matrix unless a future milestone promotes it.
- Dependency audit entries must include source URL, exact version/tag, license and activation state before production linking.

## File Ownership Guidance

- Plan 30-01 owns the local CMake/CTest release gate.
- Plan 30-02 owns the Windows native smoke runbook.
- Plan 30-03 owns PC integration guide content.
- Plan 30-04 owns dependency audit docs and final gate/checklist.

---
*Phase: 30-pc-release-gate-and-docs*
