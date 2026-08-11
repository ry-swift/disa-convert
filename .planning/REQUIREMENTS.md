# Requirements: v3.0 C++ PC CLI Export Toolkit

## Scope

v3.0 将 KiCad/GSch/DISA 互操作能力迁移为 PC 团队可交付的 Windows x64 C++ 原生 CLI。TypeScript、Web、API、WASM 和 Node provider 已按 2026-06-02 用户要求退出当前生产树；GSD 历史和 Git 历史只作为追溯材料，不再作为 release gate 或回滚入口。

## Phase 24 Baseline Facts

- [x] **P24-01**: 维护者可以在独立 `cpp/` 子树中配置、构建并运行 C++20/CMake baseline，且不破坏既有 TypeScript 验证入口。
- [x] **P24-02**: C++ baseline CLI 可以输出 SDK-like JSON envelope，覆盖 `ok`、`formatId`、`kind`、`metrics`、`diagnostics`。
- [x] **P24-03**: Phase 24 已创建 C ABI/WASM/provider placeholder，但这些边界在重规划后不再作为 v3.0 public scope 继续扩展。
- [x] **P24-04**: historical C++/TypeScript oracle helper 可以在迁移期把 C++ baseline CLI 与 TypeScript CLI 放入同一 JSON 报告中对比。

## CLI Contract Freeze

- [x] **CON-01**: 发布产物名称冻结为 `kicad-symbol-toolkit-win-x64.exe`，开发 CMake target 冻结为 `kicad-symbol-toolkit`。
- [x] **CON-02**: CLI command set 冻结为 `inspect`、`validate`、`import`、`export`、`convert`。
- [x] **CON-03**: CLI option set 冻结为 `--input/-i`、`--output/-o`、`--input-format`、`--format/-f`、`--filename`、`--max-bytes`、`--space`、`--compare-source`、`--version`、`--help`。
- [x] **CON-04**: 输入格式冻结为 `auto`、`kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`disa-json-dsym`、`disa-xml-dsym`、`disa-json-dfoo`、`disa-xml-dfoo`。
- [x] **CON-05**: 输出格式冻结为 `kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`symbol-ir-json`、`schematic-ir-json`、`disa-json-dsym`、`disa-xml-dsym`、`gftp-footprint`。
- [x] **CON-06**: stdout JSON 顶层字段冻结为 `schemaVersion: "1.0"`、`ok`、`exitCode`、`formatId`、`kind`、`metrics`、`diagnostics`、`document`、`artifacts`、`outputFiles`；stderr 只放人类可读摘要。
- [x] **CON-07**: exit code 合同冻结为 `0` 成功，`1` 解析/校验/导出失败，`2` 参数错误，`3` IO/路径/大小限制错误。
- [x] **CON-08**: fixture matrix 冻结为 `tlp250.kicad_sym`、`4xxx`、`74xGxx`、`video_schlib_VCC.*.dsym`、`BUSPCI.*.dfoo`、`MY-STM32/MY-STM32.kicad_sch`。

## Native CLI Shell And Windows Packaging

- [x] **CLI-01**: PC 用户可以运行 `kicad-symbol-toolkit --help` 和 `--version`，并获得稳定版本、构建信息和命令帮助。
- [x] **CLI-02**: PC 用户可以用参数数组调用五个 command，所有参数错误返回 exit code `2`，stdout 仍是合同 JSON。
- [x] **CLI-03**: CLI 可以按 `--max-bytes` 限制读取 UTF-8 输入，并将文件不存在、目录误用、路径越界、输出不可写和大小超限归类为 exit code `3`。
- [x] **CLI-04**: CLI 可以把单 artifact 或多 artifact 写入 `--output` 文件/目录，并在 `outputFiles` 中返回实际路径。
- [ ] **CLI-05**: Windows x64 single exe smoke 可以在 PC 目标环境验证 help/version、成功导出和 1/2/3 错误码分层。

## S-expression CST And Source Preservation

- [x] **CST-01**: C++ parser 可以对 `.kicad_sym`、`.kicad_sch` 和 `gsch_symbol_lib` 生成带 token、span、sourceText 和未知节点保留能力的 S-expression CST。
- [x] **CST-02**: C++ printer 可以对受支持 fixture 执行 canonical round-trip，并验证字符串转义、注释/未知节点策略和最多四位小数序列化。
- [x] **CST-03**: parser 资源限制覆盖 max bytes、最大深度、最大 token 数、坏字符串、非法 UTF-8 和超长 atom。

## Symbol Export Matrix

- [x] **SYM-01**: C++ core 可以从 KiCad/GSch/DISA symbol 输入生成 Symbol AST / SymbolLibraryIR，并由 C++ fixture、semantic diff 和 release matrix 回归覆盖。
- [x] **SYM-02**: C++ exporter 可以输出 `kicad-symbol-lib`、`gsch-symbol-lib`、`symbol-ir-json`、`disa-json-dsym`、`disa-xml-dsym`。
- [x] **SYM-03**: `--compare-source` 可以在写出前对 KiCad/GSch/DISA symbol route 执行 semantic diff，并在发现受支持语义差异时阻断写出。
- [x] **SYM-04**: DISA 目录回建可以稳定生成 JSON/XML DSYM artifact，并对混合 DSYM 目录、缺文件和多主文件场景输出明确 diagnostics。

## Schematic Export Matrix

- [x] **SCH-01**: C++ core 可以从 `.kicad_sch` 生成与 TypeScript oracle 等价的 Schematic AST / SchematicIR。
- [x] **SCH-02**: C++ exporter 可以输出 `kicad-schematic` 和 `schematic-ir-json`，并对 `MY-STM32/MY-STM32.kicad_sch` 执行 source-preserving 回归。
- [x] **SCH-03**: `.kicad_sch` 导出必须覆盖 embedded `lib_symbols`、symbol instances、wire、bus、junction、no-connect、labels、sheets 和 sheet_instances 的受支持语义。
- [x] **SCH-04**: 原理图导出失败时必须区分 unsupported feature、semantic mismatch、parse failure 和 IO failure，不能用模糊错误吞掉风险。

## PC Release Gate And Docs

- [x] **REL-01**: 发布负责人可以运行 CMake/CTest、C++ exe 合同测试、KiCad CLI 10.0.1 可读性验证和安全健壮性样例。
- [ ] **REL-02**: Windows x64 release matrix 必须覆盖 `tlp250.kicad_sym`、`4xxx`、`74xGxx`、`video_schlib_VCC.*.dsym`、`BUSPCI.xml.dfoo -> gftp-footprint`、`MY-STM32/MY-STM32.kicad_sch`。
- [x] **REL-03**: PC 使用指南必须以 `kicad-symbol-toolkit-win-x64.exe` 为唯一生产调用入口，说明参数数组、stdout JSON、stderr 摘要、exit code、输出目录和 rollback。
- [x] **REL-04**: C++ 生产依赖 `CLI11`、`nlohmann/json`、`pugixml` 和测试依赖 GoogleTest/CTest 在启用前必须完成版本 pin、许可证记录和安全审计记录。

## TypeScript/Web/API Decommission

- [x] **DEC-01**: 生产 build/release 路径已删除 `apps/web`、`apps/api`、`apps/cli`、TypeScript packages、Vite/Vue/Pixi/API scripts 和 Node single-exe packaging；该动作按 2026-06-02 用户要求提前完成。
- [x] **DEC-02**: WASM/C ABI targets 已退出 v3.0 生产树，后续如需恢复必须作为新里程碑重新立项。
- [x] **DEC-03**: 当前仓库保留 fixtures、PC docs、C++ source/tests、GSD history 和 CMake tooling，且本地 CMake/CTest 验证入口仍可运行。
- [x] **DEC-04**: rollback 已收敛为暂停发布当前原生 exe、保留上一版可用 exe、修复 C++ CLI 后重跑本地和 Windows 门禁；不回切 Node/Web/API/WASM 路径。

## Architecture Hardening And Format Strategy Refactor

- [x] **ARCH-01**: C++ core 必须有单一格式注册表，集中声明 `formatId`、`kind`、默认扩展名、输入能力、输出能力、目录输入支持和 compare-source 能力；CLI 参数校验不得继续新增散落格式列表。
- [x] **ARCH-02**: `inspect`、`validate`、`import`、`export`、`convert` 必须经过统一 command pipeline，固定执行 inspect、parse/metrics、领域 import/export、diagnostics 和 `CliResult` 汇总流程。
- [x] **ARCH-03**: symbol、schematic、footprint 必须通过领域 adapter 接入 pipeline；跨 kind 导出、unsupported export、lossless/source-preserving 和 compare-source 行为必须由显式能力或 adapter 策略决定。
- [x] **ARCH-04**: Phase 32 重构不得改变 PC stdout JSON 顶层字段顺序、既有字段名、成功/失败 exit code、artifact 写出和 `outputFiles` 语义。
- [x] **ARCH-05**: 新增 registry、pipeline、adapter 和 CLI contract 回归测试；新增格式时主要改 registry、对应 adapter/exporter 和测试，不需要继续改 CLI 主分发。

## Java Client JAR Integration

- [x] **JAR-01**: 客户可通过 Java 17 API 调用 `version`、`inspect`、`validate`、单文件 `convert` 和目录 `convert`，无需 JNI/JNA 或进程内 C++ ABI。
- [x] **JAR-02**: Maven 坐标固定为 `com.xpeedic.kicad.toolkit:kicad-toolkit-client:1.0.0`，公共 API 不暴露第三方 JSON 类型。
- [x] **JAR-03**: Java 客户端必须使用 executable + argument array，分离 stdout/stderr，并校验 `schemaVersion`、进程退出码、JSON `exitCode` 和 `ok` 一致性。
- [x] **JAR-04**: 默认超时为 30 秒、`maxBytes` 为 10 MiB；超时或中断必须终止子进程并清理临时资源。
- [x] **JAR-05**: 转换必须先写目标同级临时目录，成功后再原子发布；失败、超时和协议错误不得覆盖最终文件。
- [x] **JAR-06**: shaded JAR 内部重定位并审计 JSON 依赖，客户运行时无需额外 Java 依赖，且 JAR 不嵌入 Windows EXE。
- [x] **JAR-07**: 单元测试和 fake CLI 回归必须覆盖参数数组、UTF-8 路径、0/1/2/3 错误码、无效 JSON、协议不一致、超时和输出发布。
- [ ] **JAR-08**: Windows SDK 包必须包含 JAR、独立 EXE、stdout schema、README 和第三方 NOTICE，并通过真实 Windows x64 Java 17 smoke。

## Fixture Matrix

| Fixture | Input Format | Required Outputs | Primary Gate |
|---------|--------------|------------------|--------------|
| `tlp250.kicad_sym` | `kicad-symbol-lib` | KiCad symbol lib, Symbol IR JSON, DISA JSON/XML DSYM | KiCad CLI readable + semantic diff |
| `4xxx` | `gsch-symbol-lib` / auto | GSch symbol lib, KiCad symbol lib, DISA JSON/XML DSYM | TypeScript oracle + strict symbol parity |
| `74xGxx` | `gsch-symbol-lib` / auto | GSch symbol lib, KiCad symbol lib, Symbol IR JSON | TypeScript oracle + resource limits |
| `video_schlib_VCC.*.dsym` | `disa-json-dsym` / `disa-xml-dsym` | KiCad/GSch symbol lib, DSYM directory rebuild | DSYM consistency + diagnostics |
| `BUSPCI.*.dfoo` | `disa-json-dfoo` / `disa-xml-dfoo` | GFTP footprint | DFOO parse + GFTP artifact regression |
| `MY-STM32/MY-STM32.kicad_sch` | `kicad-schematic` | KiCad schematic, Schematic IR JSON | KiCad CLI 10.0.1 + schematic semantic regression |

## Future Requirements

- `.kicad_pcb`、公开 `.kicad_mod` footprint 支持、SPICE/ERC、多人协同、完整 Web UI 重写、三平台二进制和 PC in-process library 继续作为未来候选，不进入 v3.0 C++ PC CLI Export Toolkit 公共合同。

## Out Of Scope

- v3.0 不继续规划 Web UI、API server、WASM provider、Node provider、进程内格式 SDK、C ABI dynamic library 或 PC in-process library；Java JAR 只适配 CLI 进程合同。
- v3.0 不把 PixiJS、SVG、DOM、X6 或任何画布状态作为业务真相。
- v3.0 不用 TypeScript/Node single-exe packaging 作为最终生产路径。
- v3.0 不使用 C++ modules，避免 MSVC/Clang/GCC 兼容风险。

## Traceability

| Requirement | Phase |
|-------------|-------|
| P24-01, P24-02, P24-03, P24-04 | Phase 24 |
| CON-01, CON-02, CON-03, CON-04, CON-05, CON-06, CON-07, CON-08 | Phase 25 |
| CLI-01, CLI-02, CLI-03, CLI-04, CLI-05 | Phase 26 |
| CST-01, CST-02, CST-03 | Phase 27 |
| SYM-01, SYM-02, SYM-03, SYM-04 | Phase 28 |
| SCH-01, SCH-02, SCH-03, SCH-04 | Phase 29 |
| REL-01, REL-02, REL-03, REL-04 | Phase 30 |
| DEC-01, DEC-02, DEC-03, DEC-04 | Phase 31 |
| ARCH-01, ARCH-02, ARCH-03, ARCH-04, ARCH-05 | Phase 32 |
| JAR-01, JAR-02, JAR-03, JAR-04, JAR-05, JAR-06, JAR-07, JAR-08 | Phase 33 |
