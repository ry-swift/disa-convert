# C++ Release Regression Matrix

## Scope

v3.0 发布矩阵只覆盖原生 C++ CLI `kicad-symbol-toolkit` / `kicad-symbol-toolkit-win-x64.exe`。Node、TypeScript、Web、API、WASM 和 sidecar 路径不再作为发布门禁或生产调用入口。

## Fixture Matrix

| Fixture | Format | Required Gates |
|---------|--------|----------------|
| `tlp250.kicad_sym` | KiCad native symbol library | inspect、Symbol IR JSON export、KiCad symbol export、GSch export、DISA JSON/XML export。 |
| `4xxx.kicad_sym` | KiCad native symbol library | semantic diff、DISA JSON/XML round-trip guard、KiCad/GSch export。 |
| `4xxx` | `gsch_symbol_lib` | content-based detection、GSch parse、Symbol IR projection、KiCad export、GSch export。 |
| `74xGxx` | `gsch_symbol_lib` | extends/hidden pin coverage、GSch round-trip、no-extension import。 |
| `video_schlib_VCC.xml.dsym` | DISA XML DSYM | DISA XML parse、Symbol IR import、KiCad symbol export。 |
| `video_schlib_VCC.json.dsym` | DISA JSON DSYM | DISA JSON parse、Symbol IR import、KiCad symbol export。 |
| `MY-STM32/MY-STM32.kicad_sch` | KiCad schematic | inspect、Schematic IR JSON export、native schematic export、unsupported symbol export blocking。 |
| `BUSPCI.json.dfoo` | DISA JSON DFOO | inspect、Footprint IR JSON export、KiCad `.kicad_mod` export、DFOO JSON/XML round-trip、cross-kind export blocking。 |
| `BUSPCI.xml.dfoo` | DISA XML DFOO | inspect、Footprint IR JSON export、KiCad `.kicad_mod` export、DFOO JSON/XML round-trip、cross-kind export blocking。 |

## Command Gates

| Gate | Command |
|------|---------|
| Configure | `cmake -S cpp -B cpp/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON` |
| Build | `cmake --build cpp/build` |
| Full C++ regression | `ctest --test-dir cpp/build --output-on-failure` |
| CLI smoke | `cpp/build/kicad-symbol-toolkit inspect --input tlp250.kicad_sym` |
| Windows smoke | `docs/windows-cpp-release-smoke.md` runbook on Windows x64 |

## Security Gates

| Entry | Required Guardrail |
|-------|--------------------|
| CLI input | `--max-bytes` rejects oversized input before parse; external files are untrusted. |
| Output | stdout is machine JSON; stderr is human summary only; output paths are explicit user arguments. |
| PC process call | Host must pass executable + argument array, not shell strings. |
| KiCad/GSch S-expression | Parser must preserve unknown CST/source where supported and enforce depth/token limits. |
| DISA DSYM | Directory import must guard mixed/empty directories and unsupported files. |
| DISA DFOO / KiCad footprint | Unsafe XML constructs, referenced unsupported geometry/layers, missing referenced objects, `.pretty` directory input, and cross-kind footprint exports must fail with blocking diagnostics instead of silent downgrade. |

## Release Decision

A v3.0 release candidate is acceptable only when local CMake/CTest passes, Windows x64 smoke evidence passes, and the fixture matrix has no blocking diagnostics outside documented unsupported fields.
