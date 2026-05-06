---
phase: 10
slug: schematic-rendering-pipeline
status: approved
shadcn_initialized: false
preset: none
created: 2026-05-06
---

# Phase 10 — UI Design Contract

> Visual and interaction contract for frontend phases. Generated inline from `$gsd-ui-phase 10 --auto` semantics, verified against the six UI dimensions.

---

## Design System

| Property | Value |
|----------|-------|
| Tool | none |
| Preset | not applicable |
| Component library | Vue 3 local components |
| Icon library | none currently installed; use compact text/symbol controls only, or add a dedicated icon dependency in a plan before icon usage |
| Font | `ui-sans-serif`, system UI for prose; `ui-monospace` for coordinates, IDs, metrics and status chips |

### Existing Visual Direction

- Keep the current workbench direction: utilitarian EDA tool, dense but readable, no landing-page or marketing layout.
- The first viewport remains the actual schematic workspace, not an explanation page.
- The schematic canvas is the primary surface; topbar and inspector stay compact and operational.
- Do not introduce decorative gradients, orbs, large hero imagery or card-in-card layouts.

---

## Layout Contract

| Region | Contract |
|--------|----------|
| App shell | Desktop uses `grid-template-columns: minmax(0, 1fr) 320px`; schematic workspace fills remaining space |
| Topbar | Three compact zones: file/sheet identity, render status chips, tool actions |
| Canvas | Full remaining workspace height, `min-height: 420px`, no decorative frame around PixiJS canvas |
| SVG preview | Centered only when exporting/inspecting SVG; must support overflow without shifting the inspector |
| Inspector | Right rail for selected schematic element metadata and sheet metrics; read-only in Phase 10 |
| Mobile | Collapse to one column under 900px; inspector moves below canvas; topbar wraps without overlapping controls |

### Schematic Toolbar

- Required controls: renderer mode, fit-to-screen, zoom in, zoom out, reset viewport, selected item indicator.
- Pan/zoom controls must not resize the canvas or inspector when active.
- Selection state must be visible in both SVG and PixiJS projections through the same stable schematic id.

---

## Spacing Scale

Declared values should remain multiples of 4 where new UI is introduced.

| Token | Value | Usage |
|-------|-------|-------|
| xs | 4px | Inline metadata gaps, compact label gaps |
| sm | 8px | Toolbar button gaps, property row gaps |
| md | 16px | Inspector group spacing, topbar internal spacing |
| lg | 24px | Workspace padding only where canvas is not full-bleed |
| xl | 32px | SVG preview padding and empty-state breathing room |
| 2xl | 48px | Reserved for future documentation views, not canvas controls |
| 3xl | 64px | Not used in Phase 10 |

Exceptions:
- Existing `topbar` padding `18px 22px 14px` may remain to avoid unrelated visual churn.
- Existing canvas padding calculations may use renderer-specific numeric constants when tied to viewport fitting.

---

## Typography

| Role | Size | Weight | Line Height |
|------|------|--------|-------------|
| Body | 13px | 500-600 | 1.45-1.65 |
| Label | 11-12px | 700-800 | 1.2 |
| Heading | 22-26px | 800 | 1.05-1.15 |
| Metrics | 18-20px | 800 | 1 |
| Canvas text | KiCad text effects size converted from mm; do not replace with UI font sizing |

Rules:
- Do not scale font size with viewport width.
- Letter spacing stays `0`.
- Long IDs, lib IDs, labels and property values must use `overflow-wrap: anywhere`.
- KiCad schematic text rendering follows `SchematicIR` text/effects, not UI typography tokens.

---

## Color

| Role | Value | Usage |
|------|-------|-------|
| Dominant (60%) | `#f4f3ed` | App background and canvas base |
| Secondary (30%) | `#eff0eb`, `#fafbf5` | Topbar, inspector surfaces, SVG preview surface |
| Text | `#10212a`, `#263238`, `#42525d` | Headings, body text, metadata |
| KiCad symbol/body | `#840000`, `#ffffc2`, `#006464`, `#a90000` | Symbol and schematic rendering semantics |
| Accent | `#1f6feb`, `#006f6a` | Selection outlines, active mode, primary export/action buttons |
| Warning | `#9b0000` | Inspector warnings and parse/render errors |
| Grid | `#c3c6c5` | Editor or schematic viewport grid |

Accent reserved for:
- Active renderer mode.
- Selected schematic node outline and inspector highlight.
- Primary operational actions such as export, fit, reset.

Rules:
- Do not convert the interface to a single-hue blue/slate or beige-only palette; preserve the existing EDA colors plus teal/red/blue accents.
- SVG/PixiJS schematic renderer colors must be driven by render theme constants, not ad hoc CSS from DOM state.

---

## Interaction Contract

| Interaction | Contract |
|-------------|----------|
| Load schematic | Parse `MY-STM32/MY-STM32.kicad_sch` to `SchematicIR`; show a nonblank schematic sheet by default |
| Renderer mode | Switch between SVG and PixiJS projections without changing IR |
| Pan | PixiJS only; drag empty canvas to change viewport offset |
| Zoom | PixiJS only; wheel and toolbar controls update viewport scale with min/max guards |
| Fit | Recompute viewport from schematic bounds and reset pan offset |
| Hover | Highlight hit target and update transient status only; no IR mutation |
| Select | Store selected stable id in UI state; inspector displays id, kind, libId/text/page when available |
| Empty/error | Show compact operational message inside workspace region; include exact failing file or parse/render layer |

Phase 10 must not provide drag-to-edit, property editing, wire editing or export materialization controls for `.kicad_sch`.

---

## Copywriting Contract

| Element | Copy |
|---------|------|
| Primary renderer label | 原理图预览 |
| SVG mode | SVG 投影 |
| Pixi mode | PixiJS 画布 |
| Fit command | 适配 |
| Reset command | 重置视图 |
| Empty state heading | 未载入原理图 |
| Empty state body | 请选择或载入 `.kicad_sch` 文件后查看渲染结果。 |
| Parse error | 原理图解析失败：检查文件格式或查看控制台错误。 |
| Render error | 原理图渲染失败：当前 IR 节点暂不支持该投影。 |
| Inspector empty | 未选择原理图元素 |

Copy rules:
- UI 文案使用简体中文。
- Do not add in-app teaching text about implementation internals, keyboard shortcuts, or how the renderer is built.
- Error copy names the layer and suggests the next diagnostic action.

---

## Registry Safety

| Registry | Blocks Used | Safety Gate |
|----------|-------------|-------------|
| shadcn official | none | not required |
| third-party UI blocks | none | not allowed in Phase 10 without explicit plan update |

---

## Checker Sign-Off

- [x] Dimension 1 Copywriting: PASS
- [x] Dimension 2 Visuals: PASS
- [x] Dimension 3 Color: PASS
- [x] Dimension 4 Typography: PASS
- [x] Dimension 5 Spacing: PASS
- [x] Dimension 6 Registry Safety: PASS

**Approval:** approved 2026-05-06
