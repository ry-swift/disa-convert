# Requirements: KiCad Web Interop Renderer

**Defined:** 2026-05-06
**Core Value:** 任意受支持的 KiCad 符号库和原理图都能在 Web 端高保真渲染，并且 Web 编辑后的 `.kicad_sym` / `.kicad_sch` 能无语义丢失地回到 KiCad 中打开、校验和渲染。

## v1 Symbol Baseline

已完成或已形成基础能力的符号互通需求。它们是 v2 原理图互通的依赖，不在本里程碑重复实现。

- [x] **SYM-01**: User can import a KiCad 6.0+ `.kicad_sym` file containing one or more symbols.
- [x] **SYM-02**: System preserves known and unknown S-expression structures needed for safe round-trip serialization.
- [x] **SYM-03**: System represents symbol properties, hidden fields, effects, stroke/fill settings, graphics and pins in typed AST/IR.
- [x] **SYM-04**: User can render imported symbols through deterministic Web projections.
- [x] **SYM-05**: User can perform supported Web-side symbol edits and export a KiCad-readable `.kicad_sym`.

## v2.0 Requirements

Requirements for the KiCad schematic interoperability milestone. Each maps to roadmap phases.

### Document Core

- [x] **KDOC-01**: System has a shared KiCad S-expression document core used by both `.kicad_sym` and `.kicad_sch`.
- [x] **KDOC-02**: System represents common KiCad constructs including `at`, `pts`, `stroke`, `fill`, `effects`, `property`, `uuid`, text effects and boolean flags through reusable typed helpers.
- [x] **KDOC-03**: System can preserve unsupported or future KiCad nodes through CST-backed unknown entries without dropping them during export.
- [x] **KDOC-04**: System serializes edited KiCad documents with stable numeric formatting and safe string escaping.

### Schematic Format

- [x] **SCH-01**: User can import a KiCad 6+ `.kicad_sch` file with `kicad_sch` root metadata, paper settings and embedded fonts.
- [x] **SCH-02**: System parses `.kicad_sch` `lib_symbols` by reusing the existing KiCad symbol parser and Symbol IR mapping.
- [x] **SCH-03**: System represents schematic symbol instances with `lib_id`, `at`, `unit`, `body_style`, inclusion flags, `dnp`, fields_autoplaced, UUID, properties, pin UUIDs and project instances.
- [x] **SCH-04**: System represents schematic connectivity/drawing nodes including wire, bus, junction, no_connect, labels, global labels, hierarchical labels and bus entries.
- [x] **SCH-05**: System represents hierarchical sheets, sheet pins, sheet instances and project/path/page metadata without losing hierarchy identity.

### Schematic Rendering

- [x] **SRND-01**: User can render a `.kicad_sch` sheet in Web SVG using the same Symbol IR renderer for embedded library symbols.
- [x] **SRND-02**: User can render schematic symbol instances at the correct schematic coordinates, rotation, unit/body style and property override positions.
- [x] **SRND-03**: User can view wires, buses, junctions, no-connect markers, labels and hierarchical sheets with KiCad-like styling.
- [x] **SRND-04**: User can render the same Schematic IR through PixiJS for pan, zoom, selection, hover and large-canvas interaction.

### Schematic Editing

- [ ] **SEDT-01**: User can move schematic symbol instances through IR-backed edit commands and export the updated instance coordinates.
- [ ] **SEDT-02**: User can edit visible and hidden schematic symbol properties including Reference, Value, Footprint and Datasheet without corrupting unknown properties.
- [ ] **SEDT-03**: User can move and edit wire/bus endpoints, labels, junctions and no-connect markers through constrained KiCad-compatible commands.
- [ ] **SEDT-04**: System blocks or reports any Web-side edit that cannot be represented in `.kicad_sch`.

### DISA Symbol Interop

- [ ] **DINT-01**: User can import a DISA SymbolPackage `.xml.dsym` or `.json.dsym` file into a validated canonical DISA model.
- [ ] **DINT-02**: System converts supported DISA SymbolPackage symbols into `SymbolLibraryIR` / `SymbolIR` so the existing Web symbol renderer can display them.
- [ ] **DINT-03**: System preserves supported DISA object-pool semantics including IDs, subparts, shapes, text, pin attributes, electrical type, coordinates and rotation through import/export.
- [ ] **DINT-04**: User can export supported `SymbolIR` as primary DISA XML `.xml.dsym` and secondary strict JSON `.json.dsym` without changing existing `.kicad_sym`, SVG or internal JSON export behavior.
- [ ] **DINT-05**: System reports unsupported DISA objects, dangling references, duplicate IDs, invalid numbers and lossy conversions through explicit diagnostics before rendering or export.

### Connectivity

- [ ] **NET-01**: System derives a NetGraph from pin endpoints, wire/bus segments, junctions, no-connect markers, local/global/hierarchical labels and sheet pins.
- [ ] **NET-02**: System updates NetGraph after edits and reports broken, floating, ambiguous or illegal connections before export.
- [ ] **NET-03**: System preserves pin UUID and instance path mapping so KiCad can keep annotation and net identity stable after round trip.
- [ ] **NET-04**: System can compare Web-derived connectivity against KiCad/kicad-happy extracted nets for validation fixtures.

### Export And Validation

- [ ] **SVAL-01**: User can export the current Web schematic state as `.kicad_sch` with valid KiCad S-expression structure.
- [ ] **SVAL-02**: Exported `.kicad_sch` can be reopened by the TypeScript parser and retains edited coordinates, properties and connectivity structures.
- [ ] **SVAL-03**: Exported `.kicad_sch` can be opened or rendered by KiCad CLI in the configured validation environment.
- [ ] **SVAL-04**: kicad-happy or equivalent analyzer can extract components and nets from exported fixtures for semantic comparison.
- [ ] **SVAL-05**: Validation reports identify whether failures come from parser, serializer, renderer, NetGraph or KiCad CLI compatibility.

### Security And Scale

- [ ] **SSEC-01**: System rejects or safely reports malformed, oversized or excessively deep `.kicad_sch` inputs.
- [ ] **SSEC-02**: System sanitizes schematic text, labels, URLs and exported SVG to prevent injection.
- [ ] **SSEC-03**: System keeps large schematic rendering interactive by separating static symbol bodies, connectivity overlays and editor controls.
- [ ] **SSEC-04**: System preserves unknown KiCad nodes as read-only content unless a supported editor command explicitly owns them.

## Future Requirements

Deferred to future milestones. Tracked but not in v2.0 scope.

### PCB And Footprints

- **PCB-01**: User can import and render `.kicad_pcb` board geometry.
- **PCB-02**: User can edit PCB placement, routing, zones and design rules in Web.
- **FP-01**: User can import, render and edit `.kicad_mod` footprint geometry.

### Collaboration

- **COLLAB-01**: Multiple users can edit the same KiCad schematic with conflict handling.
- **COLLAB-02**: System can track revisions and compare schematic versions over time.

### Simulation And Rules

- **SIM-01**: System can run SPICE simulation from supported schematic subsets.
- **ERC-01**: System can reproduce KiCad-like ERC behavior in Web.

## Out of Scope

Explicitly excluded. Documented to prevent scope creep.

| Feature | Reason |
|---------|--------|
| Full `.kicad_pcb` editor | 原理图互通和连接语义必须先稳定，PCB 几何与规则是独立领域 |
| `.kicad_mod` footprint geometry editor | v2 只保留和编辑 symbol property 中的 footprint 引用 |
| KiCad 5 legacy `.sch` editing | v2 优先覆盖 KiCad 6+ `.kicad_sch`；legacy 可后续通过转换或只读分析支持 |
| Full SPICE/ERC replacement | v2 的目标是文件互通和基础语义验证，不替代 KiCad 仿真与 ERC |
| Arbitrary SVG/Canvas shape export | KiCad 只能表达有限原理图构造，Web-only 图形必须被拦截或提示 |
| Real-time collaboration | 单用户导入/编辑/导出闭环优先于 CRDT/OT 协同 |

## Traceability

Which phases cover which requirements. Updated during roadmap creation.

| Requirement | Phase | Status |
|-------------|-------|--------|
| KDOC-01 | Phase 8 | Complete |
| KDOC-02 | Phase 8 | Complete |
| KDOC-03 | Phase 8 | Complete |
| KDOC-04 | Phase 8 | Complete |
| SCH-01 | Phase 9 | Complete |
| SCH-02 | Phase 9 | Complete |
| SCH-03 | Phase 9 | Complete |
| SCH-04 | Phase 9 | Complete |
| SCH-05 | Phase 9 | Complete |
| SRND-01 | Phase 10 | Complete |
| SRND-02 | Phase 10 | Complete |
| SRND-03 | Phase 10 | Complete |
| SRND-04 | Phase 10 | Complete |
| SEDT-01 | Phase 11 | Pending |
| SEDT-02 | Phase 11 | Pending |
| SEDT-03 | Phase 11 | Pending |
| SEDT-04 | Phase 11 | Pending |
| DINT-01 | Phase 11.1 | Pending |
| DINT-02 | Phase 11.1 | Pending |
| DINT-03 | Phase 11.1 | Pending |
| DINT-04 | Phase 11.1 | Pending |
| DINT-05 | Phase 11.1 | Pending |
| NET-01 | Phase 12 | Pending |
| NET-02 | Phase 12 | Pending |
| NET-03 | Phase 12 | Pending |
| NET-04 | Phase 12 | Pending |
| SVAL-01 | Phase 13 | Pending |
| SVAL-02 | Phase 13 | Pending |
| SVAL-03 | Phase 13 | Pending |
| SVAL-04 | Phase 13 | Pending |
| SVAL-05 | Phase 13 | Pending |
| SSEC-01 | Phase 14 | Pending |
| SSEC-02 | Phase 14 | Pending |
| SSEC-03 | Phase 14 | Pending |
| SSEC-04 | Phase 14 | Pending |

**Coverage:**
- v2.0 requirements: 35 total
- Mapped to phases: 35
- Unmapped: 0 ✓

---
*Requirements defined: 2026-05-06*
*Last updated: 2026-05-08 after inserting Phase 11.1 DISA Symbol Library Import Export Interop*
