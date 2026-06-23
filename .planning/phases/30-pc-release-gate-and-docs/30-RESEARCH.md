# Phase 30 Research: PC Release Gate And Docs

**Phase:** 30-pc-release-gate-and-docs
**Researched:** 2026-06-02
**Status:** Ready for planning

## Scope

Phase 30 closes the v3.0 release gate for the PC team. The active production target is the native C++ CLI `kicad-symbol-toolkit-win-x64.exe`; TypeScript, Web, API, WASM and Node entrypoints are historical context only and are not current release, oracle or rollback entrypoints.

## Key Findings

### Native Release Gate

- Phase 28 and Phase 29 already provide the C++ semantic core, process CTest gates and KiCad CLI 10.0.1 schematic readback.
- Current release evidence must be re-run through CMake configure/build and CTest, not through removed root JS release scripts.
- Phase 30 needs a C++-first gate that uses the CMake/CTest toolchain and keeps Web/API/WASM/Node out of the v3.0 production path.

### Windows Boundary

- Phase 26 explicitly deferred real Windows x64 executable smoke to Phase 30.
- Windows smoke evidence must follow `docs/windows-cpp-release-smoke.md`, target the native C++ executable and run on Windows x64.
- A native Windows smoke must verify help/version, success exports and exit code 1/2/3 failure domains.
- On macOS/Linux, Phase 30 can write scripts and documentation, but REL-02 cannot be honestly marked verified without a Windows x64 run report.

### PC Documentation

- `docs/pc端使用指南.md` currently describes Node/Electron, Tauri sidecar and Qt process invocation. Phase 30 must rewrite it around `kicad-symbol-toolkit-win-x64.exe` as the only production entry.
- The PC guide must explain argument-array invocation, stdout JSON parsing, stderr summary handling, exit codes, output path behavior, size limits, diagnostics and rollback.
- Rollback must preserve the Phase 30 rule: a blocked native release is held or rolled back to the previous accepted native artifact; production release must not silently fall back to Node/Web/API paths.

### Dependency Audit

Official source check on 2026-06-02:

| Dependency | Current official candidate | License | Source |
|------------|----------------------------|---------|--------|
| CLI11 | v2.6.2, released 2026-02-26 | BSD-3-Clause | https://github.com/CLIUtils/CLI11/releases |
| nlohmann/json | v3.12.0, released 2025-04-11 | MIT | https://github.com/nlohmann/json/releases |
| pugixml | v1.15, released 2025-01-10 | MIT | https://github.com/zeux/pugixml/releases |
| GoogleTest | test dependency only | BSD-3-Clause | local policy already records optional `find_package`/FetchContent boundary |

Phase 30 does not need to enable all candidate dependencies. It must record exact version, license, source URL, whether the dependency is linked, and the approval state before any production dependency is activated.

## Risks

- Treating v2.2 Web/Node release matrix as v3.0 evidence would violate the CLI-first scope.
- Claiming Windows x64 smoke from macOS would create false release confidence.
- Adding dependency download during release gating could make offline builds non-reproducible unless versions and cache/integrity rules are pinned first.
- PC docs that mention Node sidecar as a production option would conflict with the v3.0 contract and confuse downstream integration.
- PC docs that list DFOO/footprint as v3.0 public support would conflict with the current internal-only decision.

## Recommended Plan Shape

1. Keep the C++ local release gate on CMake configure/build and CTest.
2. Keep the native Windows x64 smoke evidence path in the documented runbook.
3. Rewrite PC usage docs for native exe invocation and rollback.
4. Update dependency audit docs and final Phase 30 gate.

## References

- `.planning/phases/26-native-cli-shell-and-windows-packaging/26-03-SUMMARY.md`
- `.planning/phases/28-symbol-export-matrix/28-04-SUMMARY.md`
- `.planning/phases/29-schematic-export-matrix/29-04-SUMMARY.md`
- `docs/pc端使用指南.md`
- `docs/windows-cpp-release-smoke.md`
- `cpp/third_party/DEPENDENCIES.md`

---
*Phase: 30-pc-release-gate-and-docs*
