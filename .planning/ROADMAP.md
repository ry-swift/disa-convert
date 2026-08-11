# Roadmap: v3.0 C++ PC CLI Export Toolkit

## Overview

v3.0 的 active scope 已重规划为 PC 团队使用的 Windows x64 C++ 原生 CLI 导出/转换工具，并为客户提供 Java 17 进程适配 JAR。项目后续不再规划 Web/API/WASM/Node provider 生产路径；TypeScript/Web/API/Node/WASM 生产树已按 2026-06-02 用户要求提前退役，GSD 历史和 Git 历史只作为追溯材料保留。

## Milestone Goals

- 交付 `kicad-symbol-toolkit-win-x64.exe`，开发期 CMake target 为 `kicad-symbol-toolkit`。
- CLI 支持 `inspect`、`validate`、`import`、`export`、`convert` 五个 command。
- 输入格式覆盖 `auto`、`kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`disa-json-dsym`、`disa-xml-dsym`、`disa-json-dfoo`、`disa-xml-dfoo`。
- 输出格式覆盖 `kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`symbol-ir-json`、`schematic-ir-json`、`disa-json-dsym`、`disa-xml-dsym`、`gftp-footprint`。
- stdout 固定输出 `schemaVersion: "1.0"` PC 合同 JSON，stderr 只输出人类可读摘要，exit code 固定为 0/1/2/3。
- C++20 internal core library 复用 parser、IR、diagnostics、exporter 和 artifact writer，但本里程碑不暴露进程内格式 SDK、C ABI、WASM、Node provider 或 API server；Java JAR 只适配 CLI 进程合同。
- 当前生产树只保留 C++ CLI、fixtures、PC docs、GSD history 和 CMake tooling；DFOO/GFTP 已进入 v3.0 PC footprint 合同，KiCad `.kicad_mod` 和 footprint IR JSON 仍是内部能力和未来公共合同候选。

## Public Contract

| Area | Contract |
|------|----------|
| Binary | `kicad-symbol-toolkit-win-x64.exe` |
| Java JAR | `com.xpeedic.kicad.toolkit:kicad-toolkit-client:1.0.0`，只适配 CLI 进程合同 |
| CMake target | `kicad-symbol-toolkit` |
| Commands | `inspect`, `validate`, `import`, `export`, `convert` |
| Options | `--input/-i`, `--output/-o`, `--input-format`, `--format/-f`, `--filename`, `--max-bytes`, `--space`, `--compare-source`, `--version`, `--help` |
| stdout JSON | `schemaVersion`, `ok`, `exitCode`, `formatId`, `kind`, `metrics`, `diagnostics`, `document`, `artifacts`, `outputFiles` |
| stderr | Human-readable summary only |
| Exit codes | `0` success, `1` parse/validation/export failure, `2` argument error, `3` IO/path/size limit error |

## Phases

| Phase | Status | Name | Goal | Requirements |
|-------|--------|------|------|--------------|
| 24 | Complete | C++ Architecture And Migration Baseline | 保留已完成的 C++ 工程、DTO、placeholder 和 TS oracle baseline 事实；不再把 C ABI/WASM/provider 扩成 active scope。 | P24-01, P24-02, P24-03, P24-04 |
| 25 | Complete | GSD Re-scope And CLI Contract Freeze | 重写 active 规划，冻结 PC CLI JSON schema、命令/参数/格式/exit code 和 fixture matrix。 | CON-01, CON-02, CON-03, CON-04, CON-05, CON-06, CON-07, CON-08 |
| 26 | Complete | Native CLI Shell And Windows Packaging | 实现完整参数、IO、exit code、artifact 写出、`--version` 和 Windows x64 single exe smoke。 | CLI-01, CLI-02, CLI-03, CLI-04, CLI-05 |
| 27 | Complete | S-expression CST And Source Preservation | 实现 KiCad/GSch parser/printer、span、未知节点保留和资源限制。 | CST-01, CST-02, CST-03 |
| 28 | Complete | Symbol Export Matrix | 实现符号 AST/IR、KiCad/GSch/DISA/符号 IR 导出、DISA 目录回建和 `--compare-source`。 | SYM-01, SYM-02, SYM-03, SYM-04 |
| 29 | Complete | Schematic Export Matrix | 实现 `.kicad_sch` AST/IR、source-preserving export、`schematic-ir-json` 和 MY-STM32 回归。 | SCH-01, SCH-02, SCH-03, SCH-04 |
| 30 | In Progress | PC Release Gate And Docs | 替换 PC 使用指南，跑 Windows 发布矩阵并写明 rollback。4/4 plans executed；REL-02 pending Windows x64 smoke evidence。 | REL-01, REL-02, REL-03, REL-04 |
| 31 | Complete | TypeScript/Web/API Decommission | 按 2026-06-02 用户要求提前删除非 CLI 生产树，保留 C++ CLI、fixtures、PC docs 和 GSD history。 | DEC-01, DEC-02, DEC-03, DEC-04 |
| 32 | Complete | Architecture Hardening And Format Strategy Refactor | 用格式注册表、统一命令 pipeline 和领域 adapter 边界硬化 C++ CLI 内部架构，同时保持 PC public CLI 合同不变。 | ARCH-01, ARCH-02, ARCH-03, ARCH-04, ARCH-05 |
| 33 | In Progress | Java Client JAR Integration | 交付 Java 17 shaded JAR 和 Windows SDK 打包链路；本地实现与验证完成，等待真实 Windows x64 smoke。 | JAR-01, JAR-02, JAR-03, JAR-04, JAR-05, JAR-06, JAR-07, JAR-08 |

## Phase Details

### Phase 24: C++ Architecture And Migration Baseline

**Goal:** 保留已完成的 C++ 工程、DTO、placeholder 和 historical TypeScript oracle baseline 事实；不再把 C ABI/WASM/provider 扩成 active scope。
**Requirements**: P24-01, P24-02, P24-03, P24-04
**Plans:** 1/1 plans complete

Plans:
- [x] Phase 24: C++ Architecture And Migration Baseline (completed 2026-06-02)

### Phase 25: GSD Re-scope And CLI Contract Freeze

**Goal:** 重写 active 规划，冻结 PC CLI JSON schema、命令/参数/格式/exit code 和 fixture matrix。
**Requirements**: CON-01, CON-02, CON-03, CON-04, CON-05, CON-06, CON-07, CON-08
**Depends on:** Phase 24
**Plans:** 1/1 plans complete

Plans:
- [x] Phase 25: GSD Re-scope And CLI Contract Freeze (completed 2026-06-02)

### Phase 26: Native CLI Shell And Windows Packaging

**Goal:** 实现完整参数、IO、exit code、artifact 写出、`--version` 和 Windows x64 single exe smoke。
**Requirements**: CLI-01, CLI-02, CLI-03, CLI-04, CLI-05
**Depends on:** Phase 25
**Plans:** 3/3 plans complete

Plans:
- [x] 26-01 C++ DTO and stdout JSON contract (completed 2026-06-02)
- [x] 26-02 Native CLI shell, IO guardrails and artifact writer (completed 2026-06-02)
- [x] 26-03 CMake target, oracle wiring and Windows smoke boundary (completed 2026-06-02)

### Phase 27: S-expression CST And Source Preservation

**Goal:** 实现 KiCad/GSch parser/printer、span、未知节点保留和资源限制。
**Requirements**: CST-01, CST-02, CST-03
**Depends on:** Phase 26
**Plans:** 3/3 plans complete

Plans:
- [x] 27-01 C++ S-expression token, span and limit model (completed 2026-06-02)
- [x] 27-02 CST parser, root detection and inspect integration (completed 2026-06-02)
- [x] 27-03 Printer, canonical round-trip and resource-limit gates (completed 2026-06-02)

### Phase 28: Symbol Export Matrix

**Goal:** 实现符号 AST/IR、KiCad/GSch/DISA/符号 IR 导出、DISA 目录回建和 `--compare-source`。
**Requirements**: SYM-01, SYM-02, SYM-03, SYM-04
**Depends on:** Phase 27
**Plans:** 4/4 plans complete

Plans:
- [x] 28-01 Symbol AST and IR Foundation (completed 2026-06-02)
- [x] 28-02 Symbol Export Matrix (completed 2026-06-02)
- [x] 28-03 DISA SymbolPackage Import/Export (completed 2026-06-02)
- [x] 28-04 Semantic Diff, Batch Rebuild and Oracle Gate (completed 2026-06-02)

### Phase 29: Schematic Export Matrix

**Goal:** 实现 `.kicad_sch` AST/IR、source-preserving export、`schematic-ir-json` 和 MY-STM32 回归。
**Requirements**: SCH-01, SCH-02, SCH-03, SCH-04
**Depends on:** Phase 28
**Plans:** 4/4 plans complete

Plans:
- [x] 29-01 Schematic AST and IR Foundation
- [x] 29-02 Schematic Export Matrix
- [x] 29-03 CLI Route and Diagnostics
- [x] 29-04 Oracle and Release Gate

### Phase 30: PC Release Gate And Docs

**Goal:** 替换 PC 使用指南，跑 Windows 发布矩阵并写明 rollback。
**Requirements**: REL-01, REL-02, REL-03, REL-04
**Depends on:** Phase 29
**Plans:** 4/4 plans executed; UAT partial with REL-02 pending Windows x64 smoke evidence

Plans:
- [x] 30-01 C++ Release Matrix Gate
- [x] 30-02 Windows x64 Native Binary Smoke
- [x] 30-03 PC Usage Guide And Rollback
- [x] 30-04 Dependency Audit And Final Gate

### Phase 31: TypeScript/Web/API Decommission

**Goal:** 按 2026-06-02 用户要求提前删除非 CLI 项目部分，保留 C++ CLI、fixtures、PC docs 和 GSD history。
**Requirements**: DEC-01, DEC-02, DEC-03, DEC-04
**Depends on:** Phase 25; completed before REL-02 Windows x64 smoke evidence
**Plans:** 1/1 quick execution complete

Plans:
- [x] `260602-v5i-v3-0-c-c-cli-cmake-fixtures-pc-gsd` early decommission quick task (completed 2026-06-02)

### Phase 32: Architecture Hardening And Format Strategy Refactor

**Goal:** 用 Ports & Adapters、Strategy Registry、Template Method Pipeline 和 Capability Matrix 硬化 C++ CLI 内部结构，让新增格式优先接入 registry 和 adapter，而不是在 CLI 主入口散落字符串分支。
**Requirements**: ARCH-01, ARCH-02, ARCH-03, ARCH-04, ARCH-05
**Depends on:** Phase 29; incorporates the already-started Phase 30/31 C++-only production tree
**Plans:** 1/1 plan complete

Plans:
- [x] 32-01 Format Registry And Command Pipeline Refactor (completed 2026-06-03)

## Success Criteria

- CTest/GoogleTest 覆盖 tokenizer/parser/printer、AST/IR、serializer、diagnostics 和输出路径。
- C++ exe 合同测试覆盖 `tlp250.kicad_sym`、`4xxx`、`74xGxx`、`video_schlib_VCC.*.dsym`、`MY-STM32/MY-STM32.kicad_sch`。
- 本地 CMake/CTest 覆盖 JSON schema、diagnostics、artifacts 和 semantic diff 的当前 C++ 合同。
- KiCad CLI 10.0.1 验证受支持 KiCad native artifacts 可读、可导出。
- 安全/健壮性覆盖 max bytes、depth/token limits、坏字符串、混合 DISA 目录、unsupported format、stdout/stderr 分离和文件/目录输出。
- Windows x64 single exe smoke 是发布必跑；macOS/Linux native build 仅作为开发检查。
- 已退役的 TS/Web/API/Node/WASM 路径不得重新作为生产 release、rollback 或 smoke 入口；如需恢复必须新开里程碑。

## Current Phase

**Phase 33: Java Client JAR Integration** 已完成本地实现、Java/C++ 集成验证和 SDK 自动化脚本。JAR-08 与 REL-02 仍等待真实 Windows x64 主机 smoke 证据。

## Historical Milestones

- ✅ **v2.2 Universal Symbol Dialect Toolkit** — Phases 16-23，shipped 2026-05-21；archive: [v2.2-ROADMAP.md](./milestones/v2.2-ROADMAP.md)、[v2.2-REQUIREMENTS.md](./milestones/v2.2-REQUIREMENTS.md)、[v2.2-MILESTONE-AUDIT.md](./milestones/v2.2-MILESTONE-AUDIT.md)。
- ✅ **v2.1 Web Performance Optimization** — Phase 15 completed 2026-05-08；formal archive still pending if historical docs need consolidation.
- ✅ **v2.0 KiCad Schematic Web Interop** — Phases 8-14 shipped 2026-05-08；archive: [v2.0-ROADMAP.md](./milestones/v2.0-ROADMAP.md)、[v2.0-REQUIREMENTS.md](./milestones/v2.0-REQUIREMENTS.md)、[v2.0-MILESTONE-AUDIT.md](./milestones/v2.0-MILESTONE-AUDIT.md)。
- ✅ **v1.0 Baseline** — `.kicad_sym` 导入、AST/IR、SVG/PixiJS 渲染、基础编辑和 `.kicad_sym` 导出闭环。

## Future Candidates

These items remain outside v3.0 unless a later milestone explicitly scopes them:

- Windows/macOS/Linux 三平台原生二进制。
- PC in-process C/C++ library 或稳定 C ABI。
- `.kicad_pcb` board import、render and edit.
- 公开 KiCad `.kicad_mod` footprint geometry import、export、render and edit.
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model.
- Full SPICE simulation and ERC replacement.
- Full Web Vue/Pixi rewrite.

### Phase 33: Java Client JAR Integration

**Goal:** 交付 Java 17 shaded 客户端 JAR，以稳定进程 API 调用现有 Windows x64 C++ CLI，并提供结构化结果、超时、临时输出发布和 Windows SDK smoke。
**Requirements**: JAR-01, JAR-02, JAR-03, JAR-04, JAR-05, JAR-06, JAR-07, JAR-08
**Depends on:** Phase 32
**Plans:** 1/1 plan executed；JAR-08 pending Windows x64 smoke evidence

Plans:
- [x] 33-01-PLAN.md — Java 17 客户端、shaded JAR、SDK 打包与跨语言回归（本地完成，Windows smoke pending）
