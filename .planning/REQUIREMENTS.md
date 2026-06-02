# Requirements: v3.0 C++ Core Reimplementation

## Scope

v3.0 将 TypeScript KiCad interop 核心迁移为可复用 C++20 core，同时保留 TypeScript 生产实现作为 oracle 和回滚路径。Web Vue/Pixi UI 不在本里程碑重写，默认 provider 直到 parity gate 通过前仍为 `current-typescript`。

## Architecture And Migration Baseline

- [ ] **CXX-01**: 维护者可以在独立 `cpp/` 子树中配置、构建并运行 C++20 core baseline，且不影响现有 TypeScript build/test/release matrix。
- [ ] **CXX-02**: 维护者可以通过稳定 JSON DTO 合同比较 TypeScript、C++ native 和 C++ WASM provider 的 import/export/inspect/validate 结果。
- [ ] **CXX-03**: PC/native 集成方可以使用不暴露 STL ABI 的 C ABI facade 调用 C++ core，并显式释放返回字符串。
- [ ] **CXX-04**: Web 集成方可以通过 Emscripten/embind 的 JSON-string API 接入 C++ WASM provider，并保留 TypeScript fallback。

## Parser And Source Preservation

- [ ] **CST-01**: 用户导入 `.kicad_sym`、`.kicad_sch` 或 `gsch_symbol_lib` 时，C++ parser 可以生成带 token、span、sourceText 和未知节点保留能力的 S-expression CST。
- [ ] **CST-02**: 维护者可以对受支持 fixture 执行 canonical round-trip，并验证资源限制覆盖 max bytes、depth、tokens 和非法字符串。

## Symbol Library Core

- [ ] **SYM-01**: 用户导入 `.kicad_sym` 与 `gsch_symbol_lib` 时，C++ core 可以生成与 TypeScript 等价的 Symbol AST / SymbolLibraryIR。
- [ ] **SYM-02**: 用户导出受支持符号库时，C++ serializer 可以生成 KiCad/GSch 可读文本，并通过 semantic diff 验证零受支持语义差异。

## Schematic Core

- [ ] **SCH-01**: 用户导入 `.kicad_sch` 时，C++ core 可以生成与 TypeScript 等价的 Schematic AST / SchematicIR。
- [ ] **SCH-02**: 用户导出受支持原理图时，C++ serializer 可以保留未知节点和受支持编辑语义，并通过 `MY-STM32.kicad_sch` 回归。

## DISA And Export Matrix

- [ ] **DISA-01**: 用户可以通过 C++ core 导入/导出 DISA JSON/XML DSYM，并对 KiCad native、DISA、GSch 互转执行 strict parity。
- [ ] **DISA-02**: 当外部格式无法表达 KiCad 字段时，C++ core 必须输出 warning 或 blocking diagnostic，不能静默丢弃。

## Native CLI/API/WASM Provider

- [ ] **PROV-01**: PC/CLI 调用方可以使用 `kicad-interop-cpp import/export/convert/inspect/validate`，并获得与现有 SDK 字段一致的 stdout JSON、stderr 和 exit code。
- [ ] **PROV-02**: Node API provider registry 可以选择 `cpp-native` 或 `cpp-wasm` provider，但默认 provider 只有在 cutover gate 通过后才能从 `current-typescript` 切换。
- [ ] **PROV-03**: 浏览器和 Node WASM smoke tests 可以验证 C++ WASM JSON-string API 可加载、可调用、可 fallback。

## Cutover And Operations

- [ ] **OPS-01**: 发布负责人可以运行包含 TypeScript、C++ native、C++ WASM、CLI/API/Web、性能和安全样例的 release matrix。
- [ ] **OPS-02**: 维护者可以依据文档执行 C++ provider cutover、回滚和供应链审计。

## Future Requirements

- `.kicad_pcb`、`.kicad_mod`、SPICE/ERC、多人协同和完整 Web UI 重写继续作为未来里程碑候选，不进入 v3.0 C++ core reimplementation。

## Out Of Scope

- v3.0 不使用 C++ modules，避免 MSVC/Clang/GCC/Emscripten 兼容风险。
- v3.0 不把 PixiJS、SVG 或 DOM 作为业务真相。
- v3.0 不在 native/WASM/C ABI 边界暴露 STL 类型。

## Traceability

| Requirement | Phase |
|-------------|-------|
| CXX-01, CXX-02, CXX-03, CXX-04 | Phase 24 |
| CST-01, CST-02 | Phase 25 |
| SYM-01, SYM-02 | Phase 26 |
| SCH-01, SCH-02 | Phase 27 |
| DISA-01, DISA-02 | Phase 28 |
| PROV-01, PROV-02 | Phase 29 |
| PROV-03 | Phase 30 |
| OPS-01, OPS-02 | Phase 31 |

