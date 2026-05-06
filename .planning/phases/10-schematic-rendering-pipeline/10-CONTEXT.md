# Phase 10: Schematic Rendering Pipeline - Context

**Gathered:** 2026-05-06
**Status:** Ready for planning
**Source:** `$gsd-next` routed to Phase 10 after Phase 9 verification; `$gsd-discuss-phase 10 --auto` selected recommended defaults

<domain>
## Phase Boundary

Phase 10 将 Phase 9 已验证的 `SchematicIR` 投影为 Web 可见的原理图页面。范围包括 sheet 级坐标/viewport 模型、基于 embedded `lib_symbols` 的符号实例渲染、wire/bus/junction/no_connect/label/sheet 等原理图图元渲染，以及 PixiJS 的 pan/zoom/hover/selection 交互投影。

本阶段不实现 IR-backed schematic edit commands，不物化 `.kicad_sch` 修改，不推导 NetGraph 连接语义，不声明 KiCad CLI/kicad-happy 验证闭环；这些分别属于 Phase 11 到 Phase 13。

</domain>

<decisions>
## Implementation Decisions

### Coordinate And Sheet Layout
- **D-01:** `SchematicIR` 坐标继续保持 KiCad mm 世界坐标；Phase 10 新增的布局层只负责计算 sheet bounds、padding、viewport、Y 轴翻转和 mm-to-pixel/SVG viewBox 映射，不能把屏幕坐标写回 IR。
- **D-02:** 先以单 sheet 主视图支持 `MY-STM32/MY-STM32.kicad_sch`，bounds 由符号实例、wire/bus、labels、junction/no_connect 和 sheets 共同计算；缺失元素时提供稳定默认 bounds，避免空画布或除零。
- **D-03:** SVG 与 PixiJS 必须共享同一套 schematic layout/transform helper，避免两个 renderer 对同一 `SchematicIR` 产生不同位置解释。

### Symbol Instance Projection
- **D-04:** 原理图符号实例必须通过 `libId` 在 `SchematicIR.libSymbols` 中解析对应 `SymbolIR`，再按 instance `at`、rotation、unit、bodyStyle 和 property override 投影；禁止复制 `.kicad_sym` 图元解析逻辑。
- **D-05:** Symbol definition 的图元/pin 绘制应复用现有 symbol renderer/layout 的核心规则，但需要新增 schematic instance transform，使符号本地坐标先进入 instance 世界坐标，再进入 SVG/PixiJS viewport。
- **D-06:** Instance property 优先使用 schematic symbol instance 的 properties；当缺少可见属性时保留 symbol definition 默认属性作为 renderer fallback，但不得改变 `SchematicIR`。

### Schematic Primitive Styling
- **D-07:** Wire、bus、junction、no_connect、label、global_label、hierarchical_label、sheet 和 sheet pin 使用 KiCad-like 只读样式渲染，优先满足可读性和结构正确性，再逐步逼近 KiCad CLI 像素细节。
- **D-08:** SVG renderer 输出必须进行文本和属性转义，并使用稳定的 `data-kicad-kind` / `data-kicad-id` 标记，便于测试、调试和后续 selection 对齐。
- **D-09:** Bus、global/hierarchical label shape、sheet fill/stroke 等 Phase 10 可先覆盖 KiCad 常见形态；无法确认的视觉细节通过测试 fixture 固定行为，不能降级为 unknown 或静默忽略。

### PixiJS Interaction Projection
- **D-10:** PixiJS 本阶段只做 pan、zoom、hover 和 selection 投影；选择状态可以存放在 Vue/UI 层，但业务真相仍只能来自 `SchematicIR`。
- **D-11:** PixiJS stage 每次从 IR 和 viewport 状态重新生成显示对象，不把 PixiJS DisplayObject 作为模型缓存；后续大图性能优化可引入只读 symbol body 缓存，但缓存键必须由 IR 派生。
- **D-12:** 交互命中区域和 SVG `data-kicad-id` 使用同一稳定 id 体系，后续 Phase 11 编辑命令才能把 UI selection 映射回 `SchematicIR` 节点。

### Testing And Validation
- **D-13:** Phase 10 自动验证以 `npm run typecheck`、schematic renderer 单测、现有 full `npm test` 为基础；如引入浏览器级 PixiJS 行为验证，再补充最小 Playwright/DOM smoke test。
- **D-14:** SVG 单测至少覆盖 `MY-STM32.kicad_sch` 可生成非空 `<svg>`、包含 symbol instance、wire、junction、root sheet/page 元信息，并验证恶意文本/label 被安全转义。
- **D-15:** PixiJS/viewport 测试重点验证 transform、pan/zoom 状态、selection id 映射和空/缺失 bounds 的鲁棒性，不把 KiCad CLI 像素黄金基准提前作为阻塞项。

### the agent's Discretion
- 可新增 `src/web/render/schematic-layout.ts`、`src/web/render/svg-schematic-renderer.ts`、`src/web/pixi/SchematicCanvas.ts` 及对应测试。
- 可从 `src/web/render/svg-symbol-renderer.ts`、`src/web/render/symbol-layout.ts` 中提取跨 renderer 的 transform、style 或 text helper，但必须保持现有 symbol renderer 输出和测试不退化。
- UI 接入可以先提供最小 schematic preview 入口或测试级 renderer API；若变更 `src/web/App.vue`，必须保持现有 symbol 工作台功能完整。

</decisions>

<canonical_refs>
## Canonical References

**Downstream agents MUST read these before planning or implementing.**

### Project Planning
- `.planning/PROJECT.md` — v2.0 原理图互通目标、IR-first 约束、环境限制和关键决策。
- `.planning/REQUIREMENTS.md` — Phase 10 覆盖 SRND-01 到 SRND-04。
- `.planning/ROADMAP.md` — Phase 10 范围、成功标准和 10-01 到 10-04 计划。
- `.planning/STATE.md` — 当前 focus、Phase 9 完成状态和后续阻塞。
- `.planning/phases/09-schematic-parser-and-lossless-round-trip/09-CONTEXT.md` — `SchematicIR` 边界、embedded symbol 复用和 Phase 10 延后项。
- `.planning/phases/09-schematic-parser-and-lossless-round-trip/09-RESEARCH.md` — schematic format、IR render-readiness 和 Phase 9 架构模式。
- `.planning/phases/09-schematic-parser-and-lossless-round-trip/09-VERIFICATION.md` — Phase 9 已验证的 AST/IR 字段、fixture 覆盖和边界。
- `.planning/research/STACK.md` — SVG 作为高保真 renderer、PixiJS v8 WebGLRenderer 作为交互 renderer 的栈选择依据。

### Existing Implementation
- `src/kicad/schematic-types.ts` — `SchematicIR`、symbol instance、wire/bus/label/sheet 等 render 输入类型。
- `src/kicad/schematic-ir.ts` — `KicadSchematic` 到 `SchematicIR` 的稳定 id 和 IR 投影规则。
- `src/kicad/types.ts` — `SymbolIR`、`PropertyIR`、`PinIR` 和 symbol 图元类型。
- `src/kicad/ir.ts` — Symbol AST 到 Symbol IR、编辑 ref 和 materialization 现有模式。
- `src/web/render/symbol-layout.ts` — symbol bounds、pin endpoint、pin number placement 等 renderer 共享布局 helper。
- `src/web/render/svg-symbol-renderer.ts` — 当前 SVG renderer 的坐标翻转、转义、style 和 `data-kicad-kind` 输出模式。
- `src/web/pixi/SymbolCanvas.ts` — 当前 PixiJS 从 IR 重建 scene、mm-to-px、选择/拖拽事件和 stage 生命周期模式。
- `tests/kicad-schematic.test.ts` — `MY-STM32.kicad_sch` 和 synthetic schematic fixture 的 AST/IR 回归基准。
- `tests/svg-symbol-renderer.test.ts` — SVG renderer 的 deterministic output、文本转义和 pin/property 渲染回归基准。

### Fixtures And External Format Sources
- `MY-STM32/MY-STM32.kicad_sch` — Phase 10 主 schematic rendering fixture。
- `tlp250.kicad_sym` — symbol renderer regression fixture，确保复用 symbol renderer 时不破坏 v1 能力。
- Context7 `/websites/dev-docs_kicad` — KiCad schematic S-expression file format；用于确认 schematic 元素语义和字段命名。
- PixiJS v8 official docs — PixiJS Application、Container、Graphics、事件和 renderer 行为；优先通过 Context7/官方文档核对最新 API。

</canonical_refs>

<code_context>
## Existing Code Insights

### Reusable Assets
- `toSchematicIR(parseKicadSchematic(source))` 已提供 Phase 10 所需的 metadata、embedded `SymbolIR[]`、symbol instances、wires、junctions、labels 和 sheets。
- `createSymbolLayout(library)` 已能从 `SymbolLibraryIR` 汇总 symbol 图元、pin、properties 和 bounds，可作为 instance body 投影的基础。
- `renderSymbolLibraryToSvg(library)` 已有 SVG 转义、KiCad 色彩、text/pin/graphic 绘制模式和 deterministic string output。
- `SymbolCanvas` 已有 PixiJS v8 `Application.init`、ResizeObserver、mm-to-px transform、stage 重建和 selection overlay 模式。

### Established Patterns
- Parser/IR 与 renderer 分层清晰：renderer 只消费 IR，不读取/修改 CST 或 serializer。
- 现有代码通过中文注释说明关键跨层边界；Phase 10 新增复杂 transform、projection 和 cache 逻辑也应延续这个注释风格。
- 测试以 Vitest 为主，renderer 输出适合做结构断言和稳定片段断言；浏览器交互测试只在必要时引入。
- `exactOptionalPropertyTypes` 下对象构造避免显式写入 `undefined`，新增 render options/type helper 需要沿用此约束。

### Integration Points
- Public renderer API 应从 `src/index.ts` / `src/kicad/index.ts` 或 Web render 模块以现有风格暴露，避免调用方绕过 IR。
- Web UI 如接入 schematic preview，应从 `MY-STM32/MY-STM32.kicad_sch` fixture 解析到 `SchematicIR`，不能手写临时 SVG。
- PixiJS selection id 与 SVG `data-kicad-id` 应对应 `SchematicIR` stable ids，为 Phase 11 edit commands 预留一致映射。

</code_context>

<specifics>
## Specific Ideas

- `SchematicRenderLayout` 可包含 `symbols`、`wires`、`buses`、`labels`、`sheets`、`bounds` 和 `transform` 输入，而不是直接暴露 SVG/PixiJS 对象。
- Symbol instance renderer 需要一个局部坐标到 schematic 世界坐标的组合变换：symbol local point -> unit/body projection -> instance rotation/translation -> sheet viewport。
- 对 `MY-STM32.kicad_sch`，首批可验证的用户可见结果是：非空页面、7 个 symbol instance、28 条 wire、6 个 junction 和根 sheet instance/page 元信息。
- SVG 输出里的 text、label、property 都必须继续走 HTML/XML escape，避免 schematic label 注入到导出 SVG。
- PixiJS 初始 viewport 可以先 fit-to-bounds；pan/zoom 状态属于 UI projection state，不进入 `SchematicIR`。

</specifics>

<deferred>
## Deferred Ideas

- 原理图移动、属性编辑、wire/label 编辑命令和 `.kicad_sch` 编辑物化 — Phase 11。
- NetGraph pin-to-net、label、junction 和 hierarchy 连接语义 — Phase 12。
- KiCad CLI SVG 黄金基准、kicad-happy net 对比和导出验证 harness — Phase 13。
- 大型原理图库/多 sheet 性能缓存、安全支持矩阵和用户文档 — Phase 14。

</deferred>

---

*Phase: 10-schematic-rendering-pipeline*
*Context gathered: 2026-05-06 via `$gsd-next` planning continuation*
