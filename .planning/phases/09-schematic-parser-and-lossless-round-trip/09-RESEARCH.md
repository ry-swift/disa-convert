# Phase 9: Schematic Parser And Lossless Round Trip - Research

**Researched:** 2026-05-06
**Domain:** KiCad `.kicad_sch` S-expression parser, typed AST, Schematic IR and lossless serializer
**Confidence:** HIGH

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Phase 9 只实现 `.kicad_sch` parser、typed AST、Schematic IR 和未编辑安全回写，不实现渲染、编辑、NetGraph 或 KiCad CLI harness。
- `lib_symbols` 必须复用现有 symbol parser/IR，不重复实现 symbol 图元解析。
- 每个 supported schematic AST 节点必须保留 source CST 和 unknown entries。
- 默认 serializer 必须保留导入 source text；显式 formatting 走 CST printer 并验证 token 等价。
- 新增中文注释和文档，代码标识符保持英文。

### Acceptance Fixture
- `MY-STM32/MY-STM32.kicad_sch` 是主 fixture，覆盖 root metadata、5 个 embedded library symbols、6 个 schematic symbol instances、28 条 wire、6 个 junction、root sheet instance 和 root embedded fonts。
- 主 fixture 未覆盖的 label/bus/sheet 结构用 synthetic schematic fixture 补测。
</user_constraints>

<research_summary>
## Summary

KiCad 6+ `.kicad_sch` 与 `.kicad_sym` 同样使用 S-expression，但 schematic root 的业务实体不同：`lib_symbols` 是内嵌库符号定义，root-level `symbol` 是原理图中的实例，wire/bus/junction/labels/sheets 共同表达 sheet 上的图形和连接语义。Phase 9 的最稳妥路径是继续沿用 Phase 8 建立的 layered parsing：raw text -> generic CST -> KiCad document root -> schematic typed AST -> Schematic IR。

最佳实现不是一次性写大 parser，而是按文件层级分四步落地：

1. root metadata 和 initial IR shell；
2. embedded `lib_symbols` + schematic symbol instances；
3. connectivity/hierarchy 节点；
4. source-preserving serializer 和 round-trip tests。

这样每个计划都能独立验证，并且每一步都保留 unknown nodes。到 Phase 9 结束时，系统应能解析和重新序列化支持的 `.kicad_sch` 文件，同时为 Phase 10 渲染提供稳定 `SchematicIR`。
</research_summary>

<format_findings>
## KiCad Schematic Format Findings

### Root And Metadata
- 官方 schematic 文件以 `kicad_sch` root 开始，并包含 `(version VERSION)` 与 `(generator GENERATOR)` header。
- KiCad 10 fixture 还包含 `(generator_version "10.0")`、root `(uuid "...")`、`(paper "A4")`、root `sheet_instances` 和 `(embedded_fonts no)`。
- Parser 应允许未来 root child 通过 unknown entries 保留。

### Embedded Library Symbols
- `lib_symbols` 包含当前 schematic 使用的 symbol definitions。
- `lib_symbols` 内部 `symbol` 节点形状与 `.kicad_sym` symbol definition 高度一致，应通过现有 symbol parser 的受控 public helper 解析，而不是复制 graphic/pin/property 逻辑。
- Schematic IR 可把 embedded library symbols 同时保留为 `KicadSymbolAst[]` 和 `SymbolIR[]`，便于 Phase 10 渲染直接复用 Symbol IR。

### Schematic Symbol Instances
- Root-level `symbol` 节点引用 library identifier，并包含 position、unit、BOM/board flags、unique UUID、properties、pin UUIDs 和 project instances。
- KiCad 10 fixture 还使用 `body_style`、`exclude_from_sim`、`in_pos_files`、`dnp`、`fields_autoplaced`，这些都应进入 typed AST。
- `pin "PIN_NUMBER" (uuid PIN_UUID)` 是后续 NetGraph 和 round-trip 的关键身份映射，不应简化成 pin number 数组。

### Connectivity And Sheet Objects
- `wire` 与 `bus` 使用 `pts` point list、`stroke` 和 UUID。
- `junction` 使用 `at`、`diameter`、`color` 和 UUID。
- `no_connect` 使用 `at` 和 UUID。
- `label`、`global_label`、`hierarchical_label` 使用 text、`at`、text effects 和 UUID；global/hierarchical labels 还可能包含 shape、fields_autoplaced 和 properties。
- `sheet` 使用 `at`、`size`、fields_autoplaced、stroke、fill、UUID、mandatory sheet name/file properties、hierarchical pins 和 instances。
- Root `sheet_instances` 表达 root sheet path/page；`path "/" (page "1")` 是根 sheet 的常见形态。
</format_findings>

<architecture_patterns>
## Architecture Patterns

### Recommended Project Structure

```text
src/kicad/
├── schematic-types.ts       # Schematic AST/IR public types
├── schematic-parser.ts      # .kicad_sch CST -> typed AST
├── schematic-ir.ts          # Schematic AST -> Schematic IR
├── schematic-serializer.ts  # sourceText-preserving schematic serializer
├── parser.ts                # existing symbol parser, with exported reusable symbol/property helpers
├── cst-utils.ts             # shared KiCad CST helpers
└── index.ts                 # public exports
```

### Pattern 1: Export Reusable Symbol Parser Helpers
**What:** Add public functions such as `parseKicadSymbolDefinitionCst(list)` and `parseKicadPropertyCst(list)` around existing private parser logic.
**Why:** schematic parser can parse `lib_symbols` and instance properties without duplicating symbol-specific details.
**Risk control:** Keep existing `parseKicadSymbolLibrary` and `parseKicadSymbolLibraryCst` behavior unchanged; symbol tests must pass after export.

### Pattern 2: AST Nodes Keep Source And Unknown Entries
**What:** Each typed node includes `source: SExprList` and `unknownEntries`.
**Why:** 未编辑 round-trip 可以保留未来 KiCad 字段；后续 editor 可只物化受支持字段。

### Pattern 3: Serializer Starts Source-Preserving
**What:** `serializeKicadSchematic(ast)` mirrors symbol serializer: default returns `root.sourceText` with trailing newline policy; explicit formatting calls CST printer.
**Why:** Phase 9 的目标是安全回写，不是编辑物化。source-preserving path 最大限度避免格式漂移。

### Pattern 4: IR Is Render-Ready But Not Renderer-Owned
**What:** `toSchematicIR(ast)` copies metadata, embedded `SymbolIR[]`, symbol instances, connection items and sheets into stable ids.
**Why:** Phase 10 renderer 需要消费 IR，但渲染坐标、PixiJS objects 和 DOM 状态不能进入业务真相。
</architecture_patterns>

<validation_architecture>
## Validation Architecture

### Automated Test Matrix

| Layer | Fixture | Expected Evidence |
|-------|---------|-------------------|
| Root parser | `MY-STM32/MY-STM32.kicad_sch` | metadata exact values: version `20260306`, generator `eeschema`, generatorVersion `10.0`, paper `A4`, embeddedFonts `false` |
| Embedded library symbols | `MY-STM32/MY-STM32.kicad_sch` | `libSymbols.symbols.length === 5`, `SymbolIR` contains `Driver_FET:TLP250` |
| Schematic instances | `MY-STM32/MY-STM32.kicad_sch` | `symbols.length === 6`, first `libId === "Device:R"`, `Reference` property and pin UUIDs preserved |
| Connectivity | `MY-STM32/MY-STM32.kicad_sch` | `wires.length === 28`, `junctions.length === 6`, wire points and stroke parsed |
| Hierarchy and labels | synthetic `.kicad_sch` string | bus, bus_entry, label, global_label, hierarchical_label, no_connect, sheet, sheet pin and sheet instance parsed |
| Serializer | `MY-STM32/MY-STM32.kicad_sch` + future-token variant | default serialization equals source text; formatted serialization reparses and token-flattens equivalently |

### Commands
- Quick run: `npm test -- tests/kicad-schematic.test.ts`
- Full run: `npm test`
- Type safety: `npm run typecheck`

### Non-Goals For Validation
- KiCad CLI open/export validation is deferred to Phase 13.
- Pixel rendering comparison is deferred to Phase 10.
- NetGraph semantic comparison is deferred to Phase 12.
</validation_architecture>

<common_pitfalls>
## Common Pitfalls

### Pitfall 1: Confusing library `symbol` with schematic instance `symbol`
**What goes wrong:** Parser accidentally feeds root-level instance nodes to the symbol-definition parser.
**How to avoid:** Parse `lib_symbols` child symbols through symbol helper; parse root direct child `symbol` nodes through schematic instance parser only.

### Pitfall 2: Dropping project/path instance metadata
**What goes wrong:** UI can display a component but loses annotation identity, unit mapping or sheet path on round-trip.
**How to avoid:** Model `instances/project/path/reference/unit` for schematic symbols and `sheet_instances/path/page` for sheets.

### Pitfall 3: Over-claiming lossless edit support
**What goes wrong:** Serializer preserves unedited source but executor claims edited `.kicad_sch` materialization works.
**How to avoid:** State clearly in API docs/tests that Phase 9 serializer is unedited/source-preserving; edit materialization is Phase 11.

### Pitfall 4: Duplicating property parsing
**What goes wrong:** schematic properties diverge from symbol properties around `hide`、`show_name`、`effects` 和 unknown entries.
**How to avoid:** Export and reuse a shared property CST parser with existing symbol tests as regression guard.
</common_pitfalls>

<plan_recommendations>
## Plan Recommendations

| Plan | Primary Output | Requirements |
|------|----------------|--------------|
| 09-01 | `schematic-types.ts` + root metadata parser + initial IR shell | SCH-01 |
| 09-02 | embedded `lib_symbols` reuse + schematic symbol instance parser/IR | SCH-02, SCH-03 |
| 09-03 | connectivity, labels, sheets and sheet instances parser/IR | SCH-04, SCH-05 |
| 09-04 | source-preserving schematic serializer and full round-trip tests | SCH-01, SCH-02, SCH-03, SCH-04, SCH-05 |
</plan_recommendations>

<sources>
## Sources

### Primary
- Context7 `/websites/dev-docs_kicad` — KiCad schematic S-expression file format: header/root, `lib_symbols`, schematic symbol instances, wire/bus/junction/no_connect/labels, hierarchical sheet pins and root sheet instances.
- Existing code: `src/sexpr/*`, `src/kicad/document.ts`, `src/kicad/cst-utils.ts`, `src/kicad/parser.ts`, `src/kicad/serializer.ts`, `src/kicad/ir.ts`.

### Local Fixtures
- `MY-STM32/MY-STM32.kicad_sch` — KiCad 10 schematic fixture.
- `tlp250.kicad_sym` — existing symbol parser regression fixture.
</sources>

<metadata>
## Metadata

**Research scope:**
- KiCad schematic S-expression shape.
- Current TypeScript parser and serializer architecture.
- Incremental implementation order for parser, IR and source-preserving serializer.
- Test strategy for fixture-backed and synthetic node coverage.

**Confidence breakdown:**
- Format coverage: HIGH — grounded in KiCad official dev docs and local KiCad 10 fixture.
- Architecture fit: HIGH — follows Phase 8 verified shared document core.
- Implementation risk: MEDIUM — exporting reusable symbol parser helpers must be done carefully to avoid symbol behavior drift.
</metadata>
