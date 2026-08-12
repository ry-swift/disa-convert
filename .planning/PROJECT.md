# KiCad Symbol PC CLI Export Toolkit

## What This Is

这是一个面向 PC 团队交付的 KiCad/GSch/DISA 文件导出与转换工具项目。v3.0 的格式引擎收敛为六个平台原生 C++ CLI：Windows x86_64/ARM64、UOS V20 桌面版 x86_64/ARM64、银河麒麟 V10 桌面版 x86_64/ARM64。客户在自有 Java 8+ JAR 中通过进程合同调用相应 CLI；本仓库不再交付 Java JAR。

系统继续以 KiCad S-expression CST、Typed AST 和 Domain IR 作为语义真相；SVG、PixiJS、DOM、X6、Web UI、Node API、WASM 和 TypeScript 实现都已经退出 v3.0 生产树。历史实现只保留在 GSD 记录、里程碑归档和 Git 历史中，不作为 build/release 路径。

## Core Value

PC 团队可按目标系统和架构调用自包含 C++ CLI，客户自有 JAR 通过稳定 stdout JSON/exit code 合同安全调用；受支持语义不会在目标格式之间静默丢失。

## Current State

**Latest completed milestone:** v2.2 Universal Symbol Dialect Toolkit, shipped 2026-05-21.
**Active milestone:** v3.0 C++ PC CLI Export Toolkit.

**Milestone status:**

- v2.0 phases: 8/8 complete.
- v2.0 plans: 28/28 complete.
- v2.0 requirements: 35/35 satisfied.
- v2.0 audit: PASS, see `.planning/milestones/v2.0-MILESTONE-AUDIT.md`.
- v2.1 focus: Web performance optimization; historical only for v3.0.
- v2.2 phases: 8/8 complete.
- v2.2 plans: 22/22 complete.
- v2.2 requirements: 25/25 satisfied.
- v2.2 audit: PASS, see `.planning/milestones/v2.2-MILESTONE-AUDIT.md`.
- v2.2 shipped TypeScript SDK/CLI/Web/API interop, `gsch_symbol_lib` dialect support, PC sidecar contract and DISA semantic round-trip gate.
- Phase 24 C++ Architecture And Migration Baseline is complete and remains the C++ baseline fact.
- Phase 25 GSD Re-scope And CLI Contract Freeze is complete as of 2026-06-02.
- Phase 26 Native CLI Shell And Windows Packaging is complete as of 2026-06-02.
- Phase 27 S-expression CST And Source Preservation is complete as of 2026-06-02.
- Phase 28 Symbol Export Matrix、Phase 29 Schematic Export Matrix 和 Phase 30 PC Release Gate And Docs 已完成本地 C++ gate。
- Phase 31 decommission 已按 2026-06-02 直接用户指令提前执行；六个平台的真实目标机证据均需补齐后才能宣布相应平台 release readiness。

## Public Contract

**Binary:** 开发期 CMake target 使用 `kicad-symbol-toolkit`；发布为 Windows x86_64/ARM64 ZIP 与 UOS V20、银河麒麟 V10 双架构 tar.gz，共六个固定原生归档。每个归档固定包含 `bin/` CLI、stdout schema、客户指南、Java 示例、NOTICE 和覆盖前五者的 `SHA256SUMS`。

**Commands:** `inspect`、`validate`、`import`、`export`、`convert`。

**Options:** `--input/-i`、`--output/-o`、`--input-format`、`--format/-f`、`--filename`、`--max-bytes`、`--space`、`--compare-source`、`--version`、`--help`。

**Input formats:** `auto`、`kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`disa-json-dsym`、`disa-xml-dsym`、`disa-json-dfoo`、`disa-xml-dfoo`。

**Output formats:** `kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`symbol-ir-json`、`schematic-ir-json`、`disa-json-dsym`、`disa-xml-dsym`、`gftp-footprint`。

**stdout JSON:** CLI stdout 必须保持当前 PC 合同 JSON，顶层字段为 `schemaVersion: "1.0"`、`ok`、`exitCode`、`formatId`、`kind`、`metrics`、`diagnostics`、`document`、`artifacts`、`outputFiles`。stdout 不输出人类说明文字。

**stderr:** 只放人类可读摘要、失败原因和操作提示；结构化结果只能放 stdout JSON。

**Exit codes:** `0` 表示成功；`1` 表示解析、校验或导出失败；`2` 表示参数错误；`3` 表示 IO、路径或大小限制错误。

## Validated Capabilities

- `.kicad_sym` 可以进入通用 S-expression CST，并映射为 KiCad Symbol AST / Symbol IR — v1.0 symbol foundation.
- Web 端基于 Symbol IR 的 SVG/PixiJS 投影、基础编辑和 `.kicad_sym` 导出闭环已经建立 — v1.0 historical capability.
- `.kicad_sym` 和 `.kicad_sch` 共享 KiCad Document Core，包含共享 primitive、CST helper、root kind contract 和未知节点保留策略 — v2.0 Phase 8.
- `.kicad_sch` 支持导入、Typed AST、Schematic IR、embedded `lib_symbols` 复用和不编辑时的保真回写 — v2.0 Phase 9.
- 原理图符号实例、wire、bus、junction、no-connect、labels 和 sheets 可从 `SchematicIR` 渲染 — v2.0 Phase 10.
- IR-backed 原理图编辑命令和 `.kicad_sch` materialization 已验证 — v2.0 Phase 11.
- DISA SymbolPackage `.xml.dsym` / `.json.dsym` 可导入 canonical model、转换为 `SymbolIR` 并导出 XML/JSON DSYM — v2.0 Phase 11.1.
- `SchematicIR` 可推导 NetGraph，并对视觉编辑后的 KiCad 连接语义进行诊断和快照差异比较 — v2.0 Phase 12.
- 导出的 `.kicad_sch` 可通过 TypeScript parser、serializer、renderer、NetGraph、equivalent analyzer 和 KiCad CLI 10.0.1 验证 — v2.0 Phase 13.
- `gsch_symbol_lib` 已作为 KiCad-like symbol dialect 接入 registry，`4xxx` 和 `74xGxx` 可导入到 `SymbolLibraryIR` 并导出回目标文本格式 — v2.2 Phase 17.
- Node CLI / PC sidecar contract 已覆盖 `import`、`export`、`convert`、`inspect`、`validate`，并支持 stdin/stdout、文件路径和结构化 diagnostics — v2.2 Phase 19.
- `4xxx.kicad_sym` 通过 DISA JSON/XML 回转到 KiCad native 或 GSch 时保持受支持 `SymbolLibraryIR` 语义，四条 route 的 `semanticChangeCount` 为 0 — v2.2 Phase 23.
- `cpp/` C++20/CMake baseline、native CLI、CTest/GoogleTest scaffold 和 fixture regression matrix 已建立并通过本地 CTest 37/37 — Phase 24-31.

## Current Milestone: v3.0 C++ PC CLI Export Toolkit

**Goal:** 以六个平台原生 C++ CLI 交付受支持 KiCad/GSch/DISA/IR 互操作能力，由客户自有 Java 8+ JAR 适配正式进程合同。

**Data flow:** CLI args -> 受限 UTF-8 输入读取 -> 格式识别 -> C++ S-expression/JSON/XML parser -> Domain IR -> exporters -> artifact writer -> stdout JSON。

**Target features:**

- `cpp/` C++20 internal core library，复用 parser、IR、diagnostics、exporter 和 artifact writer。
- `kicad-symbol-toolkit` CMake target，分别在 Windows x86_64/ARM64、UOS V20 x86_64/ARM64、银河麒麟 V10 x86_64/ARM64 目标机原生构建。
- CLI 完整实现 `inspect`、`validate`、`import`、`export`、`convert`。
- KiCad symbol library、GSch symbol library、KiCad schematic、DISA JSON/XML DSYM、DFOO footprint 到 GFTP、Symbol IR JSON 和 Schematic IR JSON 格式矩阵。
- stdout JSON、stderr 摘要和 0/1/2/3 exit code 与 PC 合同一致。
- 生产 release gate 以 C++ CLI、CMake/CTest、格式/路径/失败保护 smoke、目标架构/依赖审计、精确归档结构、SHA-256 和从 `bin/` 解包复跑为准。
- 六个平台各自的真实目标机 smoke 都是相应归档发布必跑；macOS ARM64 只作为开发检查。
- Java 8+ ProcessBuilder 示例只说明客户集成合同，不新增第二套格式实现或我方 Java 发布物。

## Out Of Scope For v3.0

- 不交付 Web UI、API server、WASM provider、Node provider、进程内格式 SDK、C ABI dynamic library、PC in-process library 或我方 Java JAR。
- 不把 TypeScript SDK、Vue/Vite/Pixi、Fastify API、Node single-exe packaging 作为最终生产路径。
- 不新增 `.kicad_pcb`、公开 `.kicad_mod`、SPICE/ERC、多人协同或完整原理图编辑器。
- 不承诺 DISA canonical 对象池字节级无损；只承诺受支持 Domain IR 语义和明确 diagnostics。

## Active Work

Quick Task `260812-dw9` 正在把活动交付迁移为客户自有 JAR + 六平台原生 CLI。macOS ARM64 本地 Release/CTest/version 合同已验证；Windows x86_64/ARM64、UOS V20 x86_64/ARM64、银河麒麟 V10 x86_64/ARM64 均保持 pending，直到对应真实目标机完整 gate 通过。Phase 33 文件保留为历史记录，其我方 Java JAR 交付结论已被本次决策 supersede。

## Requirements

v3.0 requirements are tracked in `.planning/REQUIREMENTS.md`. v2.2 requirements are archived in `.planning/milestones/v2.2-REQUIREMENTS.md`.

## Future Candidates

- macOS 或其他 Linux 发行版的正式原生归档，需另开范围和真实目标机门禁。
- PC in-process C/C++ dynamic library 或稳定 C ABI，前提是 PC 产品明确需要进程内集成。
- `.kicad_pcb` board import、render、edit。
- 公开 KiCad `.kicad_mod` footprint geometry import、export、render、edit。
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model.
- Full SPICE simulation and ERC replacement.
- Backend upload queue、tenant rate limiting and API-level abuse controls.
- Additional KiCad-like dialects after the `gsch_symbol_lib` adapter proves the registry contract.

## Context

- KiCad 6+ `.kicad_sch` 使用 S-expression 根节点 `kicad_sch`，典型结构包含 `version`、`generator`、`uuid`、`paper`、`lib_symbols`、wire/bus/junction/labels、symbol instances、sheet/sheet_instances 和 embedded fonts。
- 当前仓库已有 `MY-STM32/MY-STM32.kicad_sch` 作为原理图样例，validation report 显示 parser、serializer、renderer、NetGraph、equivalent analyzer 和 KiCad CLI 阶段全部通过。
- KiCad CLI 当前可用路径是 `/Users/renyuxiao/.local/bin/kicad-cli`，版本为 `10.0.1`。
- 样例 `4xxx` 和 `74xGxx` 是本项目支持的 GSch symbol library fixtures；输入识别不能依赖文件扩展名。
- `video_schlib_VCC.*.dsym` 是 DISA JSON/XML DSYM fixture family，必须覆盖目录型 DSYM 回建与混合目录错误处理。

## Constraints

- **CLI first:** 格式处理只面向进程级 C++ CLI；客户自有 JAR 通过 ProcessBuilder 适配合同，Web/API/WASM/Node provider 只能作为历史实现或迁移期 oracle。
- **格式兼容:** `.kicad_sym` 和 `.kicad_sch` 必须按 KiCad S-expression 语义解析和生成，不能用正则或画布状态拼接文件。
- **IR first:** KiCad Domain IR 是业务真相；CLI 的 JSON、文本 artifact 和 diagnostics 都从 IR 或 source-preserving AST 派生。
- **无损保留:** 已知字段进入 typed AST/IR；未知字段和未来 KiCad 节点必须保留 CST 并随回写保留，不能静默丢弃。
- **数值精度:** 坐标和尺寸使用 mm，导出时遵循 KiCad 常用的四位小数规整，避免拖拽浮点噪声污染文件。
- **连接语义:** `.kicad_sch` 导出不能只保证视觉连线，必须通过 NetGraph 或等价语义检查验证 pin endpoint、wire、junction、label 和 sheet pin 的 KiCad 连接语义。
- **安全边界:** 外部输入、嵌入文本、URL、SVG 输出、大文件、未知节点和 DSYM 目录都必须经过大小限制、深度/token 限制、转义、路径归一化和导出 guardrail。
- **stdout/stderr 分离:** PC 调用方只解析 stdout JSON；stderr 不能影响机器解析。
- **依赖边界:** C++ 生产依赖仅允许评估 `CLI11`、`nlohmann/json`、`pugixml`；测试依赖使用 GoogleTest/CTest。生产启用前必须 pin/audit。
- **退役路径:** C++ CLI parity 通过后删除 `apps/web`、`apps/api`、`apps/cli`、TypeScript packages、Vite/Vue/Pixi/API scripts、Node single-exe packaging、WASM/C ABI targets；保留 fixtures、PC docs、C++ source/tests、GSD history 和 CMake tooling。

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| v3.0 生产交付物收敛为六平台原生 C++ CLI | 客户要求 Windows/UOS/麒麟在 x86_64/ARM64 上使用与宿主匹配的原生工具 | Active |
| CMake target 使用 `kicad-symbol-toolkit`，六个平台归档名固定 | 区分开发 target 和目标机可交付二进制，防止跨平台改名冒充 | Active |
| stdout JSON 保持 PC 合同字段，stderr 只做人类摘要 | PC 调用方可用稳定机器合同判断成功、失败、diagnostics 和输出文件 | Active |
| TypeScript 只作为迁移期 oracle | 降低 C++ parity 风险，但不再扩大 TS/Web/API 生产范围 | Active |
| 内部 C++ core library 可以保留，v3.0 不暴露进程内格式 SDK/C ABI/WASM/Node provider 或我方 Java JAR | 保持代码复用，同时避免 ABI、浏览器、服务端和第二套客户端发布边界 | Active |
| 客户在自有 Java 8+ JAR 中用 ProcessBuilder 调用 CLI | 客户保有应用依赖、线程、日志和进程生命周期控制权 | Active |
| KiCad native、GSch、DISA 和 IR 通过显式 adapter 互转 | 防止把外部格式专属字段混入核心 IR，避免静默语义污染 | Good |
| Phase 31 统一执行 TypeScript/Web/API decommission | 确保 C++ parity、Windows smoke 和 PC release docs 通过后再删除旧实现 | Active |
| 依赖启用前必须 pin/audit | C++ CLI 会进入 PC 生产链路，供应链和许可证风险需要在发布前收敛 | Active |

## Evolution

This document evolves at phase transitions and milestone boundaries.

After each new milestone:

1. Review whether "What This Is" and Core Value still match the shipped product.
2. Move shipped requirements into Validated Capabilities.
3. Define a small Active Work section for the next milestone only.
4. Keep Future Candidates explicit so PCB、footprint、collaboration、simulation、Web/API/WASM and in-process library work do not leak into CLI toolkit delivery.

---
*Last updated: 2026-08-12 after six-platform native CLI and customer-owned JAR re-scope*
