# Roadmap: KiCad Web Interop Renderer

## Overview

这条路线把项目从 `.kicad_sym` 符号互通升级为通用 KiCad Web 互通能力。v1 已形成符号库解析、IR、渲染和基础编辑导出闭环；v2 继续沿用 IR-first 架构，把 `.kicad_sch` 原理图纳入同一套 KiCad S-expression 文档核心、渲染投影、编辑命令、导出物化和验证体系。

核心推进顺序是：先抽象通用文档核心，再建立 `.kicad_sch` 保真 AST/IR，然后复用 Symbol IR 渲染原理图实例，之后补齐连线/标签/层级页编辑，最后用 NetGraph、KiCad CLI 和 kicad-happy 验证语义正确性。

## Milestone v1.0 Baseline

- [x] **Phase 1: Parser And Symbol IR Foundation** - 建立 `.kicad_sym` 导入、AST/IR 和安全序列化基础。 (completed 2026-04-28)
- [x] **Symbol Web Loop Quick Work** - 通过 quick tasks 补齐 TLP250 Web 预览、SVG/PixiJS 投影、基础编辑、JSON/SVG/`.kicad_sym` 导出和中文文档。

## Milestone v2.0 Phases

**Phase Numbering:**
- v2.0 延续既有路线编号，从 Phase 8 开始。
- 每个阶段完成后再使用 `$gsd-plan-phase <N>` 生成可执行 PLAN.md。

- [x] **Phase 8: KiCad Document Core Unification** - 抽象同时服务 `.kicad_sym` 与 `.kicad_sch` 的 KiCad S-expression 文档核心。 (completed 2026-05-06)
- [x] **Phase 9: Schematic Parser And Lossless Round Trip** - 建立 `.kicad_sch` Typed AST、Schematic IR 和保真回写闭环。 (completed 2026-05-06)
- [x] **Phase 10: Schematic Rendering Pipeline** - 复用 Symbol IR 渲染原理图符号实例，并渲染 wire、labels、junction 和 sheets。 (completed 2026-05-06)
- [x] **Phase 11: Schematic Editing Commands** - 支持原理图元件、属性、连线、标签和结点的 IR-backed 编辑与导出物化。 (completed 2026-05-08)
- [ ] **Phase 11.1: DISA Symbol Library Import Export Interop** (INSERTED) - 支持 DISA SymbolPackage 导入、XML/JSON DSYM 导出，并把导入的 DISA 符号库渲染为 Web 符号。
- [ ] **Phase 12: NetGraph Connectivity Semantics** - 建立并验证 pin-to-net、wire、label、sheet pin 和层级连接语义。
- [ ] **Phase 13: KiCad Round Trip Validation Harness** - 用 TypeScript、KiCad CLI 和 kicad-happy 建立 `.kicad_sch` 回归验证体系。
- [ ] **Phase 14: Scale Security And Product Handoff** - 强化大原理图性能、安全边界、未知节点策略和开发/用户文档。

## Phase Details

### Phase 8: KiCad Document Core Unification
**Goal**: `.kicad_sym` 和 `.kicad_sch` 共享同一套 KiCad S-expression CST、通用节点解析、数值格式化和未知节点保留策略。
**Depends on**: v1 symbol foundation
**Requirements**: [KDOC-01, KDOC-02, KDOC-03, KDOC-04]
**Success Criteria** (what must be TRUE):
  1. Symbol parser 继续通过现有 `.kicad_sym` 测试，行为不退化。
  2. 通用 helper 能表达 `at`、`pts`、`stroke`、`fill`、`effects`、`property`、`uuid` 和 boolean flags。
  3. 未知 KiCad 节点在 AST 中保留来源，并能在未编辑路径中回写。
  4. 文档核心明确区分 CST 保真层、Typed AST 层和 Domain IR 层。
**Plans**: 3 plans

Plans:
- [x] 08-01: Extract shared KiCad AST utilities from current symbol parser.
- [x] 08-02: Add document-level parse/serialize contracts and unknown-node preservation tests.
- [x] 08-03: Refactor symbol pipeline to use shared document core without behavior changes.

### Phase 9: Schematic Parser And Lossless Round Trip
**Goal**: `.kicad_sch` 可以被解析为 typed schematic AST 和 Schematic IR，并在不编辑时安全序列化回 KiCad 文件。
**Depends on**: Phase 8
**Requirements**: [SCH-01, SCH-02, SCH-03, SCH-04, SCH-05]
**Success Criteria** (what must be TRUE):
  1. User can import `MY-STM32/MY-STM32.kicad_sch` and inspect root metadata, lib symbols, wires, junctions and symbol instances.
  2. `lib_symbols` 复用现有 Symbol AST/IR，不重复实现符号图元解析。
  3. Schematic symbol instance 保留 `lib_id`、`at`、unit、UUID、pin UUID、properties 和 instances。
  4. 不编辑导出时不会丢失 sheet_instances、embedded_fonts 或未知字段。
**Plans**: 4 plans

Plans:
- [x] 09-01: Implement `.kicad_sch` root parser and metadata AST.
- [x] 09-02: Parse embedded `lib_symbols` and schematic symbol instances.
- [x] 09-03: Parse connectivity and hierarchy nodes including wires, labels and sheets.
- [x] 09-04: Add schematic serializer and lossless round-trip tests.

### Phase 10: Schematic Rendering Pipeline
**Goal**: Schematic IR 可以通过 SVG 和 PixiJS 在 Web 端渲染，并复用 Symbol IR 投影原理图中的元件实例。
**Depends on**: Phase 9
**Requirements**: [SRND-01, SRND-02, SRND-03, SRND-04]
**Success Criteria** (what must be TRUE):
  1. User can view `MY-STM32.kicad_sch` as a Web schematic sheet.
  2. Symbol instances use embedded symbol definitions and render at KiCad schematic coordinates.
  3. Wire、junction、no_connect、labels 和 sheets 使用 KiCad-like 样式显示。
  4. SVG 与 PixiJS 两条渲染路径都只消费 Schematic IR，不写持久化状态。
**Plans**: 4 plans

Plans:
- [x] 10-01: Build schematic layout and coordinate transform model.
- [x] 10-02: Render schematic symbol instances from embedded Symbol IR.
- [x] 10-03: Render wires, buses, labels, junctions, no-connects and sheets.
- [x] 10-04: Add PixiJS pan/zoom/selection projection for schematic sheets.

### Phase 11: Schematic Editing Commands
**Goal**: Web 端原理图编辑通过 Schematic IR 命令完成，并可物化回 `.kicad_sch`。
**Depends on**: Phase 10
**Requirements**: [SEDT-01, SEDT-02, SEDT-03, SEDT-04]
**Success Criteria** (what must be TRUE):
  1. User can move schematic symbol instances and export changed coordinates.
  2. User can edit Reference、Value、Footprint、Datasheet 等属性并保留隐藏属性。
  3. User can move/edit supported wire、bus、label、junction 和 no_connect 节点。
  4. Unsupported edits are blocked with explicit reason before export.
**Plans**: 4 plans

Plans:
- [x] 11-01: Add schematic element refs and edit command types.
- [x] 11-02: Implement symbol instance and property edit materialization.
- [x] 11-03: Implement wire, label, junction and no-connect edit materialization.
- [x] 11-04: Add editor guardrails and export-blocking diagnostics.

### Phase 11.1: DISA Symbol Library Import Export Interop (INSERTED)

**Goal:** Web 端可以导入 DISA SymbolPackage `.xml.dsym` / `.json.dsym`，转换为 Symbol IR 并复用现有符号渲染器显示；同时从 Symbol IR 导出标准 XML DSYM 和调试 JSON DSYM。
**Requirements**: [DINT-01, DINT-02, DINT-03, DINT-04, DINT-05]
**Depends on:** Phase 11
**Success Criteria** (what must be TRUE):
  1. User can import a DISA SymbolPackage DSYM file and see the corresponding symbol in the existing Web symbol renderer.
  2. DISA XML root namespace, object pools, ID references, geometry objects, text, attributes, subparts and pins are parsed into a validated canonical model.
  3. Supported DISA objects round-trip through Symbol IR without losing symbol name, subpart grouping, pin number/name text, electrical type, coordinates and basic graphics.
  4. Export can produce XML `.xml.dsym` as the primary interoperability artifact and strict `.json.dsym` as a developer/debug artifact.
  5. Unsupported DISA constructs produce explicit diagnostics instead of silent geometry loss or corrupt KiCad/Symbol IR output.
**Plans:** 4 plans

Plans:
- [ ] 11.1-01: Build canonical DISA SymbolPackage parser, serializer and validation layer.
- [ ] 11.1-02: Convert DISA SymbolPackage into Symbol IR for rendering.
- [ ] 11.1-03: Refactor export around canonical DISA model and add XML DSYM output.
- [ ] 11.1-04: Integrate DISA import/export into Web workflow with diagnostics.

### Phase 12: NetGraph Connectivity Semantics
**Goal**: Web 端从 Schematic IR 推导 NetGraph，并用它验证视觉编辑后的 KiCad 连接语义。
**Depends on**: Phase 11
**Requirements**: [NET-01, NET-02, NET-03, NET-04]
**Success Criteria** (what must be TRUE):
  1. System can derive nets from pin endpoints, wires, junctions and labels.
  2. NetGraph after edit identifies floating wires, illegal no-connect conflicts and ambiguous labels.
  3. Pin UUID and instance path remain stable through schematic round trip.
  4. Fixture connectivity can be compared against kicad-happy or KiCad-derived net data.
**Plans**: 3 plans

Plans:
- [ ] 12-01: Implement geometry-based connectivity extraction.
- [ ] 12-02: Add label, sheet and hierarchy-aware net resolution.
- [ ] 12-03: Add NetGraph diagnostics and semantic diff fixtures.

### Phase 13: KiCad Round Trip Validation Harness
**Goal**: 导出的 `.kicad_sch` 通过 TypeScript parser、KiCad CLI 和 kicad-happy/等价分析验证。
**Depends on**: Phase 12
**Requirements**: [SVAL-01, SVAL-02, SVAL-03, SVAL-04, SVAL-05]
**Success Criteria** (what must be TRUE):
  1. Exported schematic can be reparsed by the TypeScript parser.
  2. Configured KiCad CLI can open/export selected schematic fixtures.
  3. kicad-happy or equivalent analyzer can extract components and nets from exported files.
  4. Validation reports classify parser, serializer, renderer, NetGraph and KiCad compatibility failures.
**Plans**: 3 plans

Plans:
- [ ] 13-01: Configure KiCad CLI path and schematic validation runner.
- [ ] 13-02: Integrate kicad-happy schematic analysis or compatible net extraction.
- [ ] 13-03: Build CI-ready validation reports for schematic fixtures.

### Phase 14: Scale Security And Product Handoff
**Goal**: 原理图互通能力具备可维护的支持矩阵、安全边界、性能策略和中文开发/用户文档。
**Depends on**: Phase 13
**Requirements**: [SSEC-01, SSEC-02, SSEC-03, SSEC-04]
**Success Criteria** (what must be TRUE):
  1. Malformed, oversized or deeply nested schematics produce safe errors.
  2. Text, labels, URLs and exported SVG are sanitized.
  3. Large schematic rendering separates static symbol bodies、connectivity overlays 和 editor controls。
  4. Documentation explains supported KiCad schematic features, unsupported constructs and validation workflow.
**Plans**: 3 plans

Plans:
- [ ] 14-01: Add schematic input limits, sanitization and safe diagnostics.
- [ ] 14-02: Add large schematic rendering performance strategy and regression fixtures.
- [ ] 14-03: Write schematic interop architecture, support matrix and user workflow docs.

## Progress

**Execution Order:**
v2.0 phases execute in numeric order: 8 → 9 → 10 → 11 → 11.1 → 12 → 13 → 14

| Phase | Plans Complete | Status | Completed |
|-------|----------------|--------|-----------|
| 1. Parser And Symbol IR Foundation | 4/4 | Complete | 2026-04-28 |
| 8. KiCad Document Core Unification | 3/3 | Complete | 2026-05-06 |
| 9. Schematic Parser And Lossless Round Trip | 4/4 | Complete | 2026-05-06 |
| 10. Schematic Rendering Pipeline | 4/4 | Complete | 2026-05-06 |
| 11. Schematic Editing Commands | 4/4 | Complete | 2026-05-08 |
| 11.1. DISA Symbol Library Import Export Interop | 0/4 | Planned | - |
| 12. NetGraph Connectivity Semantics | 0/3 | Not started | - |
| 13. KiCad Round Trip Validation Harness | 0/3 | Not started | - |
| 14. Scale Security And Product Handoff | 0/3 | Not started | - |

**Coverage:**
- v2.0 requirements: 35 total
- Mapped to phases: 35
- Unmapped: 0 ✓
