# Phase 9: Schematic Parser And Lossless Round Trip - Context

**Gathered:** 2026-05-06
**Status:** Ready for planning
**Source:** `$gsd-next` routed to Phase 9 after Phase 8 verification

<domain>
## Phase Boundary

Phase 9 建立 `.kicad_sch` 的导入、Typed AST、Schematic IR 和未编辑安全回写闭环。范围包括 schematic 根元数据、`lib_symbols`、原理图符号实例、wire/bus/junction/no_connect/label/sheet 等文件语义，以及 `sheet_instances`、`embedded_fonts` 和未知节点保留。

本阶段不实现 Web 原理图渲染、交互编辑、NetGraph 语义推导、KiCad CLI 黄金渲染验证或 kicad-happy net 对比；这些分别属于 Phase 10 到 Phase 13。

</domain>

<decisions>
## Implementation Decisions

### Parser Coverage Order
- **D-01:** 先建立 `kicad_sch` root parser、metadata AST 和初始 `SchematicIR` 外壳，字段覆盖 `version`、`generator`、`generator_version`、root `uuid`、`paper`、root `embedded_fonts` 和 `unknownEntries`。
- **D-02:** `lib_symbols` 必须复用现有 symbol parser 的 AST/IR 能力；禁止复制一套 symbol 图元解析逻辑。
- **D-03:** schematic root 下的 `symbol` 节点是实例，不是库符号定义；它必须单独建模为 `SchematicSymbolInstanceAst`，保留 `lib_id`、`at`、`unit`、`body_style`、`exclude_from_sim`、`in_bom`、`on_board`、`in_pos_files`、`dnp`、`fields_autoplaced`、UUID、properties、pin UUID 和 project/path/reference/unit instances。
- **D-04:** connectivity 和 hierarchy 节点必须进入 typed AST/IR，而不是只作为 unknown 保留。Phase 9 覆盖 `wire`、`bus`、`bus_entry`、`junction`、`no_connect`、`label`、`global_label`、`hierarchical_label`、`sheet`、sheet pins、sheet `instances` 和 root `sheet_instances`。

### Lossless Round Trip Strategy
- **D-05:** KiCad S-expression CST 继续是最低保真层；每个 supported schematic AST 节点保留 `source: SExprList` 和 `unknownEntries`，未支持的 direct child 不能静默丢弃。
- **D-06:** Phase 9 serializer 的第一目标是未编辑安全回写：默认返回导入时的 source text；显式 `format: 'kicad'` 时通过 CST printer 重新排版，并用 token 等价测试证明没有语义 token 丢失。
- **D-07:** Phase 9 不做编辑物化；任何会改变 `.kicad_sch` 的 Web 编辑命令都推迟到 Phase 11。当前 round-trip 只证明 import -> AST/IR -> serialize -> reparse 的无损基础。

### Schematic IR Boundary
- **D-08:** `SchematicIR` 是 Phase 10 渲染和 Phase 11 编辑的业务真相雏形，但不能混入 SVG/PixiJS 坐标变换、DOM 状态或 NetGraph 推导结果。
- **D-09:** `lib_symbols` 在 IR 中保留 `SymbolIR` 投影；schematic symbol instance 用独立 IR 结构引用 `libId`、instance UUID、unit/bodyStyle 和实例属性覆盖，避免把 symbol definition 与 schematic placement 合并。
- **D-10:** 坐标单位保持 KiCad 原始 mm；旋转角保留在 `KicadAt.rotation`。渲染坐标系翻转、缩放、sheet viewport 都留给 Phase 10。

### Testing And Fixture Policy
- **D-11:** `MY-STM32/MY-STM32.kicad_sch` 是 Phase 9 的主 fixture，至少验证 root metadata、5 个 embedded library symbols、6 个 schematic symbol instances、28 条 wire、6 个 junction、root sheet instance 和 root embedded fonts。
- **D-12:** 对 `label`、`global_label`、`hierarchical_label`、`bus`、`bus_entry`、`sheet` 和 sheet pin 等主 fixture 不一定覆盖的节点，使用最小 synthetic `.kicad_sch` fixture 补齐单元测试。
- **D-13:** Phase 9 自动验证以 `npm run typecheck`、`npm test -- tests/kicad-schematic.test.ts` 和 `npm test` 为准；KiCad CLI 路径缺失不是本阶段阻塞项。

### the agent's Discretion
- 可新增 `src/kicad/schematic-types.ts`、`src/kicad/schematic-parser.ts`、`src/kicad/schematic-ir.ts`、`src/kicad/schematic-serializer.ts` 和 `tests/kicad-schematic.test.ts`。
- 可以把当前 symbol parser 中通用的 property / symbol definition 解析函数以受控方式导出，供 schematic parser 复用；导出时必须保持现有 symbol parser 行为和测试不退化。
- Schematic AST 命名可采用 `KicadSchematic`、`SchematicRootAst` 或类似风格，但对外 public entrypoint 必须从 `src/index.ts` 可访问。

</decisions>

<specifics>
## Specific Ideas

- KiCad 官方 dev docs（Context7 `/websites/dev-docs_kicad`）明确 `kicad_sch` 根包含 `(version ...)`、`(generator ...)` 和后续 schematic 内容；`lib_symbols` 是 schematic 内嵌符号库；root-level `symbol` 是使用库符号的实例。
- `MY-STM32/MY-STM32.kicad_sch` 当前包含 KiCad 10 生成的 `(version 20260306)`、`(generator "eeschema")`、`(generator_version "10.0")`、root uuid、A4 paper、5 个 `lib_symbols` 顶层符号定义、6 个 schematic symbol instances、28 条 wire、6 个 junction、root `sheet_instances` 和 `(embedded_fonts no)`。
- 对 properties 的处理应与 symbol parser 一致：保留 key/value、`at`、`show_name`、`do_not_autoplace`、`hide`、`effects` 和 unknown entries。
- 对 malformed optional fields 继续遵循 Phase 8 helper 策略：可选字段不应导致非预期 throw；真正缺失关键字段才抛 typed parse error。

</specifics>

<canonical_refs>
## Canonical References

**Downstream agents MUST read these before planning or implementing.**

### Project Planning
- `.planning/PROJECT.md` — v2.0 原理图互通目标、约束、关键决策和环境限制。
- `.planning/REQUIREMENTS.md` — Phase 9 覆盖 SCH-01 到 SCH-05。
- `.planning/ROADMAP.md` — Phase 9 范围、成功标准和四项计划。
- `.planning/STATE.md` — Phase 8 完成状态、当前 focus 和已知阻塞。
- `.planning/phases/08-kicad-document-core-unification/08-CONTEXT.md` — Phase 8 锁定的 document core 边界。
- `.planning/phases/08-kicad-document-core-unification/08-RESEARCH.md` — KiCad document core 架构研究。
- `.planning/phases/08-kicad-document-core-unification/08-VERIFICATION.md` — Phase 8 已验证的共享 primitive、helper 和 root contract。

### Existing Implementation
- `src/kicad/document.ts` — `parseKicadDocumentRoot` 已识别 `kicad_sch` root。
- `src/kicad/document-types.ts` — shared KiCad primitives、text effects、stroke/fill 和 unknown entry 类型。
- `src/kicad/cst-utils.ts` — direct child、uuid、color、boolean、point、pts、stroke、fill、effects helper。
- `src/kicad/parser.ts` — 当前 `.kicad_sym` parser、property parser 逻辑和 symbol AST 构造方式。
- `src/kicad/serializer.ts` — sourceText-preserving serializer 模式。
- `src/kicad/ir.ts` — Symbol AST -> Symbol IR 和 CST materialization 现有模式。
- `src/kicad/types.ts` — 当前 symbol AST/IR public type 风格。
- `tests/kicad-document-core.test.ts` — Phase 8 document root 和 helper 回归测试。
- `tests/kicad-symbol.test.ts` — symbol parser、IR 和 serializer 回归基准。

### Fixtures And External Format Sources
- `MY-STM32/MY-STM32.kicad_sch` — Phase 9 主 schematic fixture。
- `tlp250.kicad_sym` — symbol parser regression fixture。
- Context7 `/websites/dev-docs_kicad` — KiCad schematic S-expression file format，覆盖 `kicad_sch` header、`lib_symbols`、symbol instances、wire/bus/junction/no_connect/labels、sheet/sheet pins 和 root sheet instances。

</canonical_refs>

<code_context>
## Existing Code Insights

### Reusable Assets
- `parseKicadDocumentRoot(input)` 已经把原始文本解析为单一 KiCad document root，并能区分 `symbol-library` 与 `schematic`。
- `parseAt`、`parsePts`、`parseStroke`、`parseFill`、`parseTextEffects`、`parseUuid`、`parseColor`、`optionalBooleanChild` 可以直接服务 schematic 节点解析。
- `serializeKicadSymbolLibraryCst` 的 sourceText-preserving 策略可作为 schematic serializer 的最小风险模板。
- `toSymbolLibraryIR` 已经能把 embedded symbol definitions 投影为 `SymbolIR`；Phase 9 不需要重写 symbol 图元 IR。

### Established Patterns
- Parser 层保留原始 CST source 和 unknown entries；IR 层只提供 renderer/editor 所需的稳定业务模型。
- `withOptional` 是 exact optional property types 下的标准对象构造方式，新增 schematic parser 也必须沿用。
- 测试使用 Vitest 和本地 fixture，测试文件即便被 `.gitignore` 忽略也应按 GSD 计划精确纳入版本控制。

### Integration Points
- 新 schematic public API 应通过 `src/kicad/index.ts` 和根 `src/index.ts` 暴露。
- 新 tests 应与现有 `tests/kicad-document-core.test.ts`、`tests/kicad-symbol.test.ts` 一起通过 `npm test`。
- Phase 10 renderer 将消费 `SchematicIR`，因此 Phase 9 的 IR 字段应表达 render 所需的 symbol instance、wire、label、junction 和 sheet 数据，但不实现 renderer。

</code_context>

<deferred>
## Deferred Ideas

- Web schematic SVG/PixiJS renderer、viewport、selection 和 pan/zoom — Phase 10。
- IR-backed schematic edit commands 和 `.kicad_sch` 编辑物化 — Phase 11。
- NetGraph pin-to-net、label 和 hierarchy 连接语义 — Phase 12。
- KiCad CLI/kicad-happy semantic validation harness — Phase 13。
- malformed/oversized schematic 安全限制和大图性能策略 — Phase 14。

</deferred>

---

*Phase: 09-schematic-parser-and-lossless-round-trip*
*Context gathered: 2026-05-06 via `$gsd-next` planning continuation*
