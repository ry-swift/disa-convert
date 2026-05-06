# Phase 10: Schematic Rendering Pipeline - Research

**Researched:** 2026-05-06
**Domain:** KiCad `.kicad_sch` Web SVG/PixiJS rendering from `SchematicIR`
**Confidence:** HIGH

<user_constraints>
## User Constraints From CONTEXT.md

### Locked Decisions
- `SchematicIR` 坐标保持 KiCad mm 世界坐标；renderer/layout 层负责 bounds、viewport、Y 轴翻转和屏幕投影。
- SVG 与 PixiJS 必须共享同一套 schematic layout/transform helper。
- Symbol instance 必须通过 `libId` 查找 embedded `SymbolIR` 并叠加 instance transform；禁止复制 `.kicad_sym` 图元解析。
- PixiJS 在 Phase 10 只做 read-only pan、zoom、hover、selection 投影，不实现 schematic edit commands。
- SVG 输出必须转义文本并提供稳定 `data-kicad-kind` / `data-kicad-id`，便于结构测试和后续 selection 对齐。

### Requirement IDs
- SRND-01: Web SVG 渲染 `.kicad_sch` sheet，并复用 embedded library symbols。
- SRND-02: Symbol instances 以正确 schematic coordinates、rotation、unit/body style 和 property override positions 渲染。
- SRND-03: Wires、buses、junctions、no-connect markers、labels 和 hierarchical sheets 以 KiCad-like 样式显示。
- SRND-04: 同一 `SchematicIR` 可通过 PixiJS 支持 pan、zoom、selection、hover 和大画布交互。
</user_constraints>

<research_summary>
## Summary

Phase 10 的关键不是重写 KiCad parser，而是在 Phase 9 已验证的 `SchematicIR` 上建立一条 renderer-neutral projection pipeline：

1. `SchematicIR` -> `SchematicRenderLayout`：收集 bounds、stable ids、symbol instance projection inputs 和 schematic primitive layout。
2. `SchematicRenderLayout` -> SVG：生成确定性的 `<svg>` 字符串，覆盖 symbol instances、connectivity primitives、labels 和 sheets。
3. `SchematicRenderLayout` -> PixiJS：用同一 transform 创建 read-only 交互画布，维护 viewport state、hover state 和 selected id。
4. 测试验证：Vitest 先锁定 layout transform、SVG structure、文本转义、fixture 计数和 PixiJS viewport 纯函数；必要时追加最小浏览器 smoke。

最佳实施顺序是先抽 shared layout，再做 symbol instance SVG，再做 schematic primitives，最后接 PixiJS interaction。这样每个计划都有独立可验证输出，并且后续 Phase 11 编辑命令可以复用 stable id 和 selection mapping。
</research_summary>

<format_findings>
## KiCad Schematic Rendering-Relevant Findings

### Symbol Instances
- KiCad schematic `symbol` instance 通过 library identifier 引用 `lib_symbols` 中的 symbol definition。
- Instance `at` 提供 X/Y 坐标和旋转角；`unit` 指定多单元符号中的目标 unit。
- Instance properties 与 symbol definition properties 是不同层次；renderer 应优先显示 instance properties，以反映 schematic 上的 Reference/Value 等覆盖。
- Pin UUIDs 是后续 connectivity/NetGraph 的身份基础，Phase 10 selection id 不应只依赖 pin number 或 text。

### Wires, Buses And Labels
- `wire` / `bus` 使用 point list、stroke 和 UUID，是 sheet 上最直接的连接视觉元素。
- `junction`、`no_connect`、`label`、`global_label`、`hierarchical_label` 都带有 position/UUID 等 render inputs。
- Text-like nodes 必须使用 XML/SVG escaping；不能把 schematic text 直接拼进 SVG。

### Hierarchical Sheets
- `sheet` 包含 position、size、stroke、fill、sheet properties、sheet pins 和 instances。
- Phase 10 只渲染 sheet boundary、sheet name/file properties 和 pins；跨 sheet navigation 或 hierarchy editing 属于后续能力。
</format_findings>

<pixijs_findings>
## PixiJS v8 Findings

- PixiJS v8 使用 `const app = new Application(); await app.init({...})` 的异步初始化模式，当前 `SymbolCanvas` 已符合该模式。
- v8 中 DOM 挂载使用 `app.canvas`，当前代码同样已经使用 `host.value.appendChild(app.canvas)`。
- Pointer interaction 需要为 stage 或 display objects 设置 `eventMode = 'static'`，并可通过 `hitArea` 提供稳定命中区域。
- Pan/zoom/selection 应作为 UI projection state 管理；每次根据 IR、layout 和 viewport state 重建 stage，符合当前 `SymbolCanvas` 的设计边界。
</pixijs_findings>

<architecture_patterns>
## Architecture Patterns

### Pattern 1: Shared Schematic Layout

Recommended files:

```text
src/web/render/schematic-layout.ts
tests/schematic-layout.test.ts
```

Responsibilities:
- Build `SchematicRenderLayout` from `SchematicIR`.
- Resolve `SchematicSymbolInstanceIR.libId` to `SymbolIR`.
- Compute schematic bounds from symbol instance projected bounds, wires/buses points, junction/no_connect points, label positions and sheets.
- Export pure transform helpers such as `createSchematicViewport`, `schematicPointToSvgPoint`, `transformSymbolPoint`.

Why:
- Keeps SVG and PixiJS coordinate behavior identical.
- Keeps renderer screen coordinates outside `SchematicIR`.

### Pattern 2: SVG Renderer As Deterministic Baseline

Recommended files:

```text
src/web/render/svg-schematic-renderer.ts
tests/svg-schematic-renderer.test.ts
```

Responsibilities:
- Render one `<svg data-kicad-renderer="schematic-ir-svg">`.
- Emit groups: `symbols`, `wires`, `buses`, `junctions`, `no-connects`, `labels`, `sheets`.
- Emit stable `data-kicad-id` values from `SchematicIR`.
- Escape all user/file text through local SVG text/attribute escaping helpers.

Why:
- SVG output is easy to unit-test structurally before browser canvas work.
- Existing `svg-symbol-renderer.ts` provides proven patterns for deterministic string output.

### Pattern 3: Symbol Renderer Reuse Through Projection Helpers

Recommended approach:
- Extract or add helper functions that can render a single `SymbolIR` under an external transform.
- Do not duplicate symbol parser or symbol graphics interpretation.
- If extracting private SVG helpers is too invasive, implement a scoped `renderSchematicSymbolInstanceToSvg` that consumes `SymbolIR` and mirrors existing symbol drawing behavior in a minimal adapter, then refactor shared helpers only when tests prove parity.

Risk:
- Over-extracting `svg-symbol-renderer.ts` can regress v1 symbol rendering. Keep initial extraction narrow and covered by `tests/svg-symbol-renderer.test.ts`.

### Pattern 4: PixiJS Read-Only Canvas

Recommended files:

```text
src/web/pixi/SchematicCanvas.ts
tests/schematic-viewport.test.ts
```

Responsibilities:
- Create PixiJS `Application` with v8 async `init`.
- Maintain viewport state: `scale`, `offsetX`, `offsetY`, selected id, hover id.
- Draw primitives and symbol instances from `SchematicRenderLayout`.
- Set `eventMode` / `hitArea` on selection overlays, not on business model objects.

Why:
- Matches current `SymbolCanvas` stage rebuild model.
- Avoids treating PixiJS DisplayObjects as persistent data truth.
</architecture_patterns>

<validation_architecture>
## Validation Architecture

### Automated Test Matrix

| Layer | Fixture | Expected Evidence |
|-------|---------|-------------------|
| Layout bounds | `MY-STM32/MY-STM32.kicad_sch` via `toSchematicIR` | Bounds are finite and include all 7 symbol instances, 28 wires and 6 junctions |
| Transform | synthetic points | KiCad Y axis is flipped consistently for SVG/PixiJS viewport helpers |
| SVG renderer | `MY-STM32/MY-STM32.kicad_sch` | Output contains `<svg`, `data-kicad-renderer="schematic-ir-svg"`, symbol/wire/junction groups and stable ids |
| Text escaping | synthetic schematic label/property | Output contains escaped `&lt;unsafe&amp;text&gt;` and does not contain raw `<unsafe` |
| Symbol reuse | `MY-STM32/MY-STM32.kicad_sch` | Embedded `Driver_FET:TLP250` or matching libId is resolved from `SchematicIR.libSymbols` |
| PixiJS viewport | pure viewport helper tests | Pan/zoom/fit state produces deterministic scale/offset and clamps min/max scale |
| Full regression | repository test suite | `npm run typecheck` and `npm test` remain green |

### Commands

- Quick layout/SVG run: `npm test -- tests/schematic-layout.test.ts tests/svg-schematic-renderer.test.ts`
- PixiJS pure helper run: `npm test -- tests/schematic-viewport.test.ts`
- Full run: `npm run typecheck && npm test`

### Non-Goals For Validation

- KiCad CLI pixel comparison is deferred to Phase 13.
- NetGraph semantic validation is deferred to Phase 12.
- Manual UI approval is not required for Phase 10 unless a browser-only PixiJS behavior cannot be covered by pure tests.
</validation_architecture>

<common_pitfalls>
## Common Pitfalls

### Pitfall 1: Mixing Screen Coordinates Into IR
**What goes wrong:** Renderer pan/zoom state leaks into `SchematicIR`, corrupting later edit/export semantics.
**How to avoid:** Keep viewport state in Web/Pixi layer and keep layout transforms pure.

### Pitfall 2: Duplicating Symbol Semantics
**What goes wrong:** Schematic renderer interprets symbol primitives separately and diverges from symbol renderer behavior.
**How to avoid:** Resolve embedded `SymbolIR` and reuse existing symbol layout/render rules where practical.

### Pitfall 3: Treating SVG As Trusted HTML
**What goes wrong:** Schematic labels or properties inject raw XML/HTML into rendered SVG.
**How to avoid:** Escape every text node and attribute; test malicious label/property strings.

### Pitfall 4: Over-claiming Interaction
**What goes wrong:** Plan claims editing support because selection exists.
**How to avoid:** State explicitly that selection is read-only in Phase 10; mutation commands are Phase 11.

### Pitfall 5: Canvas Blankness From Bounds Errors
**What goes wrong:** Missing bounds or zero dimensions produce blank SVG/PixiJS output.
**How to avoid:** Bounds helper must use safe fallback extents and tests must assert nonblank output.
</common_pitfalls>

<plan_recommendations>
## Plan Recommendations

| Plan | Primary Output | Requirements |
|------|----------------|--------------|
| 10-01 | `schematic-layout.ts` + layout/viewport tests | SRND-01, SRND-02 |
| 10-02 | SVG schematic renderer with symbol instance reuse | SRND-01, SRND-02 |
| 10-03 | SVG schematic primitives for wires/buses/labels/junctions/sheets | SRND-03 |
| 10-04 | PixiJS read-only schematic canvas and viewport interaction | SRND-04 |
</plan_recommendations>

<sources>
## Sources

### Primary
- Context7 `/websites/dev-docs_kicad` — KiCad schematic symbol instance、wire/bus、labels 和 sheet S-expression format。
- Context7 `/pixijs/pixijs` — PixiJS v8 `Application.init`、`app.canvas`、pointer interaction、`eventMode` 和 `hitArea` usage。

### Local Code And Fixtures
- `src/kicad/schematic-types.ts` — Schematic AST/IR render input types。
- `src/kicad/schematic-ir.ts` — `SchematicIR` projection and stable id rules。
- `src/web/render/svg-symbol-renderer.ts` — deterministic SVG renderer baseline。
- `src/web/render/symbol-layout.ts` — symbol bounds and layout helper baseline。
- `src/web/pixi/SymbolCanvas.ts` — PixiJS v8 canvas lifecycle and stage rebuild pattern。
- `tests/kicad-schematic.test.ts` — schematic fixture coverage。
- `MY-STM32/MY-STM32.kicad_sch` — Phase 10 main rendering fixture。
</sources>

<metadata>
## Metadata

**Research scope:**
- KiCad schematic render-relevant entities.
- Existing TypeScript IR and renderer architecture.
- PixiJS v8 application/event model.
- Test strategy for rendering pipeline without over-claiming edit or net semantics.

**Confidence breakdown:**
- KiCad format interpretation: HIGH — grounded in official KiCad dev docs and Phase 9 verified parser tests.
- PixiJS API fit: HIGH — current code already follows v8 `Application.init` and `app.canvas` patterns.
- Implementation risk: MEDIUM — symbol instance projection needs careful transform composition and should be covered by focused tests.
</metadata>
