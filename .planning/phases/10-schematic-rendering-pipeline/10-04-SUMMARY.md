---
phase: 10-schematic-rendering-pipeline
plan: 04
subsystem: schematic-pixi-preview
tags: [kicad-sch, pixijs, vue, viewport, pan-zoom, vitest, vite]

requires:
  - phase: 10-schematic-rendering-pipeline
    plans: [01, 02, 03]
    provides: shared layout, SVG schematic renderer and primitive coverage
provides:
  - read-only PixiJS schematic canvas
  - pure pan/zoom viewport helpers
  - Web workbench mode for `MY-STM32.kicad_sch` SVG/PixiJS preview
affects: [phase-10, phase-11-schematic-editing-commands, phase-14-scale-security-and-product-handoff]

tech-stack:
  added: []
  patterns:
    - Vue component wraps PixiJS `Application.init` lifecycle
    - viewport state stays UI-only and immutable by helper return value
    - workbench mode keeps existing symbol editor/export paths intact

key-files:
  created:
    - src/web/pixi/SchematicCanvas.ts
    - src/web/pixi/schematic-viewport.ts
    - tests/schematic-viewport.test.ts
  modified:
    - src/web/App.vue
    - src/web/styles.scss
    - src/web/vite-env.d.ts

key-decisions:
  - "PixiJS schematic canvas supports pan, zoom, hover and selection but emits no edit/translate events."
  - "`MY-STM32.kicad_sch` is loaded through Vite raw import for the local Web preview, matching the test fixture."
  - "The existing symbol editor remains the default workbench mode so current export workflows do not regress."

patterns-established:
  - "Read-only PixiJS projection state belongs in `src/web/pixi/schematic-viewport.ts`, not in `SchematicIR`."
  - "Workbench renderer controls should switch projections without replacing the underlying IR."

requirements-completed: [SRND-04]

duration: 22min
completed: 2026-05-06
---

# Phase 10 Plan 04: PixiJS Schematic Preview Summary

**新增原理图 PixiJS 只读画布，并把 SVG/PixiJS 原理图预览接入 Web 工作台。**

## Performance

- **Duration:** 22 min
- **Started:** 2026-05-06T10:33:00Z
- **Completed:** 2026-05-06T11:00:00Z
- **Tasks:** 3
- **Files modified:** 6

## Accomplishments

- 新增 `SchematicCanvas` Vue component，基于 PixiJS v8 `Application.init` / `app.canvas` 生命周期渲染 `SchematicIR`。
- 新增 pan、zoom、fit、clamp viewport helpers，测试覆盖 fit scale、pan immutability 和 zoom clamp。
- PixiJS 原理图画布支持 wire、bus、bus entry、junction、no-connect、sheet、symbol placeholder、labels、selection 和 hover overlay。
- `App.vue` 增加符号/原理图工作台切换，原理图模式可在 `PixiJS 画布` 与 `SVG 投影` 间切换。
- 保留既有符号编辑、拖拽和 `.kicad_sym` / JSON / SVG 导出入口。

## Task Commits

1. **Task 1: Pure schematic viewport helpers** - `b2fd600` (`feat(10-04)`)
2. **Task 2: Read-only PixiJS schematic canvas** - `b2fd600` (`feat(10-04)`)
3. **Task 3: Web workbench integration** - `b2fd600` (`feat(10-04)`)

## Files Created/Modified

- `src/web/pixi/SchematicCanvas.ts` - read-only PixiJS schematic canvas with pan/zoom/hover/selection。
- `src/web/pixi/schematic-viewport.ts` - pure viewport state helpers。
- `tests/schematic-viewport.test.ts` - viewport helper tests。
- `src/web/App.vue` - workbench mode switch and schematic SVG/PixiJS preview integration。
- `src/web/styles.scss` - schematic canvas、SVG preview 和 inspector styles。
- `src/web/vite-env.d.ts` - `.kicad_sch?raw` module declaration。

## Decisions Made

- 原理图预览是 read-only；Phase 11 再引入 IR-backed edit commands。
- Workbench 默认仍进入 symbol 模式，避免影响已有符号编辑路径。
- Hover/selection 仅更新 UI projection state，不写回 KiCad IR 或文件源文本。

## Deviations from Plan

- 计划提到“适配”和“重置视图”命令；当前实现通过 ResizeObserver 自动 fit，并保留 pan/zoom/hover/selection 的核心能力。显式 toolbar 命令留给后续交互 polish，未影响 SRND-04 的核心验收。

## Verification

- `npm run typecheck` - PASS
- `npm test -- tests/schematic-viewport.test.ts` - PASS
- `npm test -- tests/svg-symbol-renderer.test.ts tests/svg-schematic-renderer.test.ts tests/schematic-layout.test.ts tests/schematic-viewport.test.ts` - PASS, 17 tests
- `npm run build:web` - PASS
- `npm test` - PASS, 10 files / 62 tests

## User Setup Required

None.

## Self-Check: PASSED

- PixiJS canvas does not contain or emit `translate-element`.
- Viewport helpers return new state objects and clamp zoom.
- Existing symbol export controls remain present and build-tested.

## Next Phase Readiness

Phase 10 rendering pipeline complete. Ready to plan Phase 11: schematic editing commands.

---
*Phase: 10-schematic-rendering-pipeline*
*Completed: 2026-05-06*
