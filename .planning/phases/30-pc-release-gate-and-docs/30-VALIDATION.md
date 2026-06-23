# Phase 30 Validation Strategy

**Phase:** 30-pc-release-gate-and-docs
**Created:** 2026-06-02

## Release Evidence Required

| Requirement | Evidence |
|-------------|----------|
| REL-01 | CMake configure/build and CTest pass for the current C++ CLI tree; KiCad CLI readback remains an external compatibility check where available. |
| REL-02 | Windows x64 smoke report passes for `kicad-symbol-toolkit-win-x64.exe` and covers all frozen fixtures. |
| REL-03 | PC usage guide names only the native exe as production entry and documents stdout/stderr/exit/output/rollback. |
| REL-04 | Dependency audit records exact versions, licenses, source URLs and activation state for CLI11, nlohmann/json, pugixml and GoogleTest/CTest. |

## Local Automated Gates

```bash
cmake -S cpp -B cpp/build
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

In a clean environment without system packages for `nlohmann_json` and `pugixml`,
use the `cpp-fetch-deps` preset or an equivalent pre-populated dependency cache.

Expected local result:

- CTest reports all C++ process and core tests passing.
- The C++ CLI executable is produced under the configured CMake build tree.
- No Web, API, WASM, Node or TypeScript production build path is required for v3.0 release evidence.

## Windows x64 Gate

Windows smoke must run on an actual Windows x64 host:

```powershell
# Follow docs/windows-cpp-release-smoke.md on a Windows x64 host.
```

Expected result:

- executable reports help/version successfully;
- success exports cover `tlp250.kicad_sym`, `4xxx`, `74xGxx`, `video_schlib_VCC.*.dsym` and `MY-STM32/MY-STM32.kicad_sch`;
- failure samples prove exit code `1`, `2` and `3` remain distinct;
- JSON report is written under `.planning/validation/windows-cpp-smoke-report.json`.

If this repository is being executed on macOS/Linux, the plan may add the smoke script and runbook, but Phase 30 should not claim Windows x64 evidence until that command is run on Windows.

## Manual Review Gates

- PC guide review: verify no production instruction tells PC to call Node, Web, API, WASM or old sidecar paths, and verify DFOO/footprint is not listed as v3.0 public support.
- Dependency audit review: verify no new dependency is enabled without exact version/license/source record.
- Rollback review: verify rollback path is explicit and does not hide failed C++ release gates.

---
*Phase: 30-pc-release-gate-and-docs*
