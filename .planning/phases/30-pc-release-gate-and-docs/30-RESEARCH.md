# Phase 30 Research: PC Release Gate And Docs

**Phase:** 30-pc-release-gate-and-docs
**Researched:** 2026-06-02
**Status:** Ready for planning

## Scope

Phase 30 closes the v3.0 release gate for the PC team. The active production target is the native C++ CLI `kicad-symbol-toolkit-win-x64.exe`; TypeScript, Web, API, WASM and Node entrypoints remain migration oracle or historical context only until Phase 31 removes non-CLI production paths.

## Key Findings

### Native Release Gate

- Phase 28 and Phase 29 already provide the C++ semantic core, process CTest gates, C++/TypeScript oracle coverage and KiCad CLI 10.0.1 schematic readback.
- The existing root `release:matrix` script is still v2.2-era and includes package build, Vitest, PC sidecar, Web build and Node CLI smoke. It must not be treated as the v3.0 production release gate.
- Phase 30 needs a C++-first gate that aggregates `pnpm run test:cpp`, `pnpm run oracle:cpp`, schematic KiCad validation and fixture-by-fixture C++ CLI output checks.

### Windows Boundary

- Phase 26 explicitly deferred real Windows x64 executable smoke to Phase 30.
- `scripts/pc-exe-smoke.mjs` validates the old Node SEA executable and fails outside Windows. It is useful as a pattern for process invocation and JSON assertions, but its target artifact is not the v3.0 production binary.
- A native Windows smoke must accept a C++ executable path, default to `dist-cpp/kicad-symbol-toolkit-win-x64.exe`, run on Windows x64, and verify help/version, success exports and exit code 1/2/3 failure domains.
- On macOS/Linux, Phase 30 can write scripts and documentation, but REL-02 cannot be honestly marked verified without a Windows x64 run report.

### PC Documentation

- `docs/pc-integration-contract.md` currently describes Node/Electron, Tauri sidecar and Qt process invocation. Phase 30 must rewrite it around `kicad-symbol-toolkit-win-x64.exe` as the only production entry.
- The PC guide must explain argument-array invocation, stdout JSON parsing, stderr summary handling, exit codes, output path behavior, size limits, diagnostics and rollback.
- Rollback must preserve the Phase 30 rule: TypeScript oracle may be used for comparison before Phase 31, but production release should not silently fall back to Node/Web/API paths.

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

## Recommended Plan Shape

1. Add a C++ release matrix script and root script entry.
2. Add a native Windows x64 smoke script/documented report path.
3. Rewrite PC usage docs for native exe invocation and rollback.
4. Update dependency audit docs and final Phase 30 gate.

## References

- `.planning/phases/26-native-cli-shell-and-windows-packaging/26-03-SUMMARY.md`
- `.planning/phases/28-symbol-export-matrix/28-04-SUMMARY.md`
- `.planning/phases/29-schematic-export-matrix/29-04-SUMMARY.md`
- `package.json`
- `scripts/cpp-ts-oracle.mjs`
- `scripts/validate-kicad-schematic-roundtrip.mjs`
- `scripts/pc-exe-smoke.mjs`
- `docs/pc-integration-contract.md`
- `cpp/third_party/DEPENDENCIES.md`

---
*Phase: 30-pc-release-gate-and-docs*
