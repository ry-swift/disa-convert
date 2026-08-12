# Roadmap: v3.0 C++ PC CLI Export Toolkit

## Overview

v3.0 的 active scope 已重规划为 Windows x86_64/ARM64、UOS V20 桌面版 x86_64/ARM64、银河麒麟 V10 桌面版 x86_64/ARM64 六个平台原生 C++ CLI。客户在自有 Java 8+ JAR 中通过进程合同调用；本仓库不再生产 Java JAR。TypeScript/Web/API/Node/WASM 和 Phase 33 Java 适配层只保留历史记录。

## Milestone Goals

- 开发期 CMake target 为 `kicad-symbol-toolkit`；六个平台分别交付固定命名的 ZIP/tar.gz 原生归档，包内固定为 `bin/` CLI、stdout schema、客户指南、Java 示例、NOTICE 和全文件 `SHA256SUMS`。
- CLI 支持 `inspect`、`validate`、`import`、`export`、`convert` 五个 command。
- 输入格式覆盖 `auto`、`kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`disa-json-dsym`、`disa-xml-dsym`、`disa-json-dfoo`、`disa-xml-dfoo`。
- 输出格式覆盖 `kicad-symbol-lib`、`gsch-symbol-lib`、`kicad-schematic`、`symbol-ir-json`、`schematic-ir-json`、`disa-json-dsym`、`disa-xml-dsym`、`gftp-footprint`。
- stdout 固定输出 `schemaVersion: "1.0"` PC 合同 JSON，stderr 只输出人类可读摘要，exit code 固定为 0/1/2/3。
- C++20 internal core library 复用 parser、IR、diagnostics、exporter 和 artifact writer，但本里程碑不暴露进程内格式 SDK、C ABI、WASM、Node provider、API server 或我方 Java JAR；客户自有 JAR 只适配 CLI 进程合同。
- 当前生产树只保留 C++ CLI、fixtures、PC docs、GSD history 和 CMake tooling；DFOO/GFTP 已进入 v3.0 PC footprint 合同，KiCad `.kicad_mod` 和 footprint IR JSON 仍是内部能力和未来公共合同候选。

## Public Contract

| Area | Contract |
|------|----------|
| Binary | 六个平台固定归档中的 `bin/kicad-symbol-toolkit.exe` 或 `bin/kicad-symbol-toolkit` |
| Java integration | 客户自有 Java 8+ JAR 使用 ProcessBuilder；参考 `examples/customer-java/ProcessBuilderExample.java` |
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
| 26 | Complete | Native CLI Shell And Windows Packaging | 历史阶段完成参数、IO、exit code、artifact 写出和 `--version` 基线；六平台 CLI-05 目标机门禁由 quick task `260812-dw9` 接续。 | CLI-01, CLI-02, CLI-03, CLI-04 |
| 27 | Complete | S-expression CST And Source Preservation | 实现 KiCad/GSch parser/printer、span、未知节点保留和资源限制。 | CST-01, CST-02, CST-03 |
| 28 | Complete | Symbol Export Matrix | 实现符号 AST/IR、KiCad/GSch/DISA/符号 IR 导出、DISA 目录回建和 `--compare-source`。 | SYM-01, SYM-02, SYM-03, SYM-04 |
| 29 | Complete | Schematic Export Matrix | 实现 `.kicad_sch` AST/IR、source-preserving export、`schematic-ir-json` 和 MY-STM32 回归。 | SCH-01, SCH-02, SCH-03, SCH-04 |
| 30 | In Progress | PC Release Gate And Docs | 活动 release gate 已扩展到 Windows/UOS/麒麟双架构；六个真实目标机报告全部 pending。 | REL-01, REL-02, REL-03, REL-04 |
| 31 | Complete | TypeScript/Web/API Decommission | 按 2026-06-02 用户要求提前删除非 CLI 生产树，保留 C++ CLI、fixtures、PC docs 和 GSD history。 | DEC-01, DEC-02, DEC-03, DEC-04 |
| 32 | Complete | Architecture Hardening And Format Strategy Refactor | 用格式注册表、统一命令 pipeline 和领域 adapter 边界硬化 C++ CLI 内部架构，同时保持 PC public CLI 合同不变。 | ARCH-01, ARCH-02, ARCH-03, ARCH-04, ARCH-05 |
| 33 | Superseded | Java Client JAR Integration | 历史 Java 17 shaded JAR 路线已由客户自有 JAR + 六平台原生 CLI 决策取代；Phase 33 文件保留追溯。 | JAR-01, JAR-02, JAR-03, JAR-04, JAR-05, JAR-06, JAR-07, JAR-08 |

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

**Goal:** 维护 PC 使用指南，跑六平台原生发布矩阵并写明逐平台 rollback。
**Requirements**: REL-01, REL-02, REL-03, REL-04
**Depends on:** Phase 29
**Plans:** 4/4 historical plans executed；`260812-dw9` 扩展六平台门禁，六个真实目标机 pass report pending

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
- Windows x86_64/ARM64、UOS V20 x86_64/ARM64、银河麒麟 V10 x86_64/ARM64 各自的真实目标机 smoke 是相应归档发布必跑；macOS ARM64 仅作为开发检查。
- 已退役的 TS/Web/API/Node/WASM 路径不得重新作为生产 release、rollback 或 smoke 入口；如需恢复必须新开里程碑。

## Current Phase

**Quick Task 260812-dw9: Customer-Owned JAR And Six Native CLIs** 已完成活动范围迁移实现；macOS ARM64 本地验证通过，六个正式目标均等待真实目标机门禁。Phase 33 Java JAR 路线已 superseded，不再等待或发布 JAR-08 产物。

**Active requirements:** CLI-05、REL-02、REL-03；六平台脚本和固定归档已实现，CLI-05/REL-02 在六个真实目标机全部通过前保持 pending。

## Historical Milestones

- ✅ **v2.2 Universal Symbol Dialect Toolkit** — Phases 16-23，shipped 2026-05-21；archive: [v2.2-ROADMAP.md](./milestones/v2.2-ROADMAP.md)、[v2.2-REQUIREMENTS.md](./milestones/v2.2-REQUIREMENTS.md)、[v2.2-MILESTONE-AUDIT.md](./milestones/v2.2-MILESTONE-AUDIT.md)。
- ✅ **v2.1 Web Performance Optimization** — Phase 15 completed 2026-05-08；formal archive still pending if historical docs need consolidation.
- ✅ **v2.0 KiCad Schematic Web Interop** — Phases 8-14 shipped 2026-05-08；archive: [v2.0-ROADMAP.md](./milestones/v2.0-ROADMAP.md)、[v2.0-REQUIREMENTS.md](./milestones/v2.0-REQUIREMENTS.md)、[v2.0-MILESTONE-AUDIT.md](./milestones/v2.0-MILESTONE-AUDIT.md)。
- ✅ **v1.0 Baseline** — `.kicad_sym` 导入、AST/IR、SVG/PixiJS 渲染、基础编辑和 `.kicad_sym` 导出闭环。

## Future Candidates

These items remain outside v3.0 unless a later milestone explicitly scopes them:

- macOS 或其他 Linux 发行版正式归档。
- PC in-process C/C++ library 或稳定 C ABI。
- `.kicad_pcb` board import、render and edit.
- 公开 KiCad `.kicad_mod` footprint geometry import、export、render and edit.
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model.
- Full SPICE simulation and ERC replacement.
- Full Web Vue/Pixi rewrite.

### Phase 33: Java Client JAR Integration

**Goal:** 历史目标为交付 Java 17 shaded 客户端 JAR；该交付方式已被 2026-08-12 客户自有 JAR 决策 supersede。
**Requirements**: JAR-01, JAR-02, JAR-03, JAR-04, JAR-05, JAR-06, JAR-07, JAR-08
**Depends on:** Phase 32
**Plans:** 1/1 historical plan executed；不再收集 JAR-08 发布证据

Plans:
- [x] 33-01-PLAN.md — 历史 Java 17 客户端实现记录（生产模块已由 `260812-dw9` 移除）
