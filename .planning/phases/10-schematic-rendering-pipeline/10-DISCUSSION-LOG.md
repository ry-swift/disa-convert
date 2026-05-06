# Phase 10: Schematic Rendering Pipeline - Discussion Log

> **Audit trail only.** Do not use as input to planning, research, or execution agents.
> Decisions are captured in CONTEXT.md — this log preserves the alternatives considered.

**Date:** 2026-05-06T09:44:14Z
**Phase:** 10-schematic-rendering-pipeline
**Mode:** `$gsd-discuss-phase 10 --auto`
**Areas discussed:** Coordinate And Sheet Layout, Symbol Instance Projection, Schematic Primitive Styling, PixiJS Interaction Projection, Testing And Validation

---

## Coordinate And Sheet Layout

| Option | Description | Selected |
|--------|-------------|----------|
| Shared layout helper | SVG 与 PixiJS 共用 schematic layout/transform，IR 保持 KiCad mm 坐标 | ✓ |
| Renderer-local transforms | 每个 renderer 自己计算 bounds 和坐标变换 | |
| Store screen coordinates in IR | 把 viewport/pixel 坐标写入 `SchematicIR` 方便 UI 使用 | |

**User's choice:** Auto-selected shared layout helper.
**Notes:** 该选择延续 Phase 9 的 IR-first 边界，避免 SVG/PixiJS 对同一 schematic 产生不同位置解释。

---

## Symbol Instance Projection

| Option | Description | Selected |
|--------|-------------|----------|
| Reuse embedded Symbol IR | 通过 `libId` 查找 `SchematicIR.libSymbols`，复用现有 symbol renderer/layout 并叠加 instance transform | ✓ |
| Duplicate symbol drawing for schematic | 为 schematic symbol instance 重新实现一套 symbol 图元绘制 | |
| Flatten symbols into schematic primitives | 在 IR 阶段把 symbol body 展开为原理图图元 | |

**User's choice:** Auto-selected reuse embedded Symbol IR.
**Notes:** 该选择符合 Phase 9 的 locked decision：`lib_symbols` 必须复用现有 symbol parser/IR，symbol definition 与 schematic placement 保持分离。

---

## Schematic Primitive Styling

| Option | Description | Selected |
|--------|-------------|----------|
| KiCad-like deterministic styling | 先覆盖 wire/bus/junction/no_connect/labels/sheets 的常见 KiCad-like 外观，并输出稳定测试标记 | ✓ |
| Pixel-perfect CLI clone first | Phase 10 立即以 KiCad CLI 像素黄金基准作为阻塞目标 | |
| Minimal placeholder drawing | 只画 bounding boxes 或临时线框，后续再补视觉细节 | |

**User's choice:** Auto-selected KiCad-like deterministic styling.
**Notes:** Phase 10 的目标是 Web 可见渲染管线；KiCad CLI 黄金验证闭环属于 Phase 13，不提前作为阻塞项。

---

## PixiJS Interaction Projection

| Option | Description | Selected |
|--------|-------------|----------|
| Read-only pan/zoom/hover/selection | PixiJS 只做交互投影，selection state 与 viewport state 留在 UI 层，不写持久化 IR | ✓ |
| Edit-capable canvas now | 本阶段直接实现拖拽编辑和导出物化 | |
| SVG-only first | Phase 10 不做 PixiJS 交互投影 | |

**User's choice:** Auto-selected read-only pan/zoom/hover/selection.
**Notes:** 编辑命令与 `.kicad_sch` materialization 明确属于 Phase 11；本阶段只建立可交互查看基础。

---

## Testing And Validation

| Option | Description | Selected |
|--------|-------------|----------|
| Vitest structural renderer checks plus optional browser smoke | 先验证 SVG 非空、元素计数、转义、transform 与 selection id；PixiJS 必要时加最小浏览器 smoke | ✓ |
| Full visual pixel regression now | 本阶段即建立完整截图和像素 diff 基线 | |
| Manual UI verification only | 依赖人工打开页面确认渲染 | |

**User's choice:** Auto-selected Vitest structural renderer checks plus optional browser smoke.
**Notes:** 该选择与当前测试栈匹配，能快速锁定 renderer contract；完整 visual diff 可在 KiCad CLI 验证阶段扩展。

---

## the agent's Discretion

- 具体文件拆分、内部 helper 命名、renderer option 细节和最小 UI 接入方式由执行阶段按现有代码风格决定。
- 若需要查 PixiJS v8 API 或 KiCad schematic format 细节，优先使用 Context7/官方文档确认最新行为。

## Deferred Ideas

- IR-backed schematic edit commands and `.kicad_sch` materialization — Phase 11。
- NetGraph connectivity semantics — Phase 12。
- KiCad CLI/kicad-happy validation harness — Phase 13。
- Scale/security/product handoff — Phase 14。
