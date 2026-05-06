# Phase 10: Schematic Rendering Pipeline - Pattern Map

**Mapped:** 2026-05-06
**Source:** Phase 10 CONTEXT.md, UI-SPEC.md and RESEARCH.md

<pattern_summary>
## Summary

Phase 10 should follow the existing IR-first renderer split:

- `src/kicad/*` remains parser/AST/IR ownership.
- `src/web/render/*` owns deterministic SVG/layout helpers.
- `src/web/pixi/*` owns PixiJS lifecycle and interaction projection.
- `tests/*renderer*.test.ts` and new schematic layout tests own renderer contract verification.

No existing file should treat DOM/SVG/PixiJS state as business truth.
</pattern_summary>

<target_files>
## Target Files And Closest Analogs

| Planned File | Role | Closest Existing Analog | Pattern To Reuse |
|--------------|------|-------------------------|------------------|
| `src/web/render/schematic-layout.ts` | Shared schematic bounds, transform and instance projection input | `src/web/render/symbol-layout.ts` | Pure functions, readonly layout items, KiCad mm bounds, renderer-neutral helpers |
| `src/web/render/svg-schematic-renderer.ts` | Deterministic SVG projection from `SchematicIR` | `src/web/render/svg-symbol-renderer.ts` | `render*ToSvg` API, normalized options, local `svgOpen`/`svgElement`, escaping, `data-kicad-kind` attrs |
| `src/web/pixi/SchematicCanvas.ts` | PixiJS read-only schematic canvas | `src/web/pixi/SymbolCanvas.ts` | Vue `defineComponent`, async `Application.init`, ResizeObserver, stage rebuild from IR |
| `tests/schematic-layout.test.ts` | Layout and transform unit tests | `tests/kicad-symbol.test.ts`, `tests/svg-symbol-renderer.test.ts` | Fixture parsing, exact coordinate assertions, deterministic helper assertions |
| `tests/svg-schematic-renderer.test.ts` | SVG structure/security tests | `tests/svg-symbol-renderer.test.ts` | `toContain`, escaping assertions, nonblank SVG, stable data attrs |
| `tests/schematic-viewport.test.ts` | PixiJS viewport pure helper tests | `tests/kicad-schematic.test.ts` | Focused utility tests without browser dependency |
| `src/web/App.vue` | Optional schematic preview integration | Existing `src/web/App.vue` | Compact workbench topbar + inspector, no landing page |
| `src/web/styles.scss` | Optional schematic UI styles | Existing `src/web/styles.scss` | Grid shell, compact toolbar, inspector rail, mobile collapse |
</target_files>

<code_patterns>
## Existing Code Patterns

### Pattern: Renderer-Neutral Layout

Current analog: `src/web/render/symbol-layout.ts`

Important traits:
- Exports readonly layout item interfaces.
- `createSymbolLayout(library)` throws on empty symbol library.
- Bounds remain in KiCad mm world coordinates.
- Helper functions such as `pinEndPoint` and `rectangleCorners` are pure and testable.

Phase 10 application:
- `createSchematicLayout(ir)` should return finite bounds and arrays for symbols, wires, buses, labels, sheets and node markers.
- Empty or partial schematic input should use stable fallback bounds instead of throwing when a renderer can still show an empty sheet.

### Pattern: Deterministic SVG Strings

Current analog: `src/web/render/svg-symbol-renderer.ts`

Important traits:
- Public API returns a string, not DOM nodes.
- Normalizes render options.
- Uses local helpers for SVG attrs and text escaping.
- Emits `data-kicad-renderer` and `data-kicad-kind` markers.

Phase 10 application:
- `renderSchematicToSvg(ir, options)` should emit `data-kicad-renderer="schematic-ir-svg"`.
- Every renderable schematic node should carry `data-kicad-id` where IR provides one.
- Labels/properties must escape `<`, `>`, `&` in text and attributes.

### Pattern: PixiJS Rebuild From IR

Current analog: `src/web/pixi/SymbolCanvas.ts`

Important traits:
- `Application` is created in `onMounted` and initialized with `await app.init`.
- Canvas is appended through `app.canvas`.
- Stage is cleared and rebuilt on prop changes.
- Interaction emits semantic refs instead of mutating PixiJS objects as model.

Phase 10 application:
- `SchematicCanvas` should accept `ir: SchematicIR`, `selectedElementId`, and viewport controls.
- Pan/zoom state can live inside component refs or be controlled by parent props, but must not alter IR.
- Hit overlays should emit stable ids matching SVG `data-kicad-id`.

### Pattern: Fixture-Backed Tests

Current analogs:
- `tests/kicad-schematic.test.ts`
- `tests/svg-symbol-renderer.test.ts`

Phase 10 application:
- Parse `MY-STM32/MY-STM32.kicad_sch` in tests and project with `toSchematicIR`.
- Assert concrete fixture counts: 7 symbol instances, 28 wires, 6 junctions.
- Add synthetic schematic string for malicious label/property escaping if main fixture lacks unsafe text.
</code_patterns>

<integration_points>
## Integration Points

- `src/kicad/schematic-ir.ts` provides the render input; Phase 10 must not modify parser or serializer unless tests prove a missing IR field is required.
- `src/kicad/index.ts` already exports schematic parser/IR/types; renderer imports can use `../../kicad/index.js`.
- `src/web/App.vue` currently assumes symbol-only mode. If adding schematic preview UI, keep symbol export/editor workflow intact and add schematic mode without replacing existing state.
- `package.json` has no browser test runner script beyond Vite/Vitest; avoid adding heavy tooling unless PixiJS behavior cannot be verified with pure helpers.
</integration_points>

<risk_flags>
## Risk Flags

- Extracting too much from `svg-symbol-renderer.ts` can regress symbol rendering. Keep changes narrow and run `npm test -- tests/svg-symbol-renderer.test.ts`.
- Using text labels for zoom/tool buttons is acceptable only because no icon library is installed. If a plan adds an icon library, controls should use standard plus/minus/fit/reset icons.
- Do not introduce `.kicad_sch` edit UI in Phase 10; selection is read-only until Phase 11.
- Do not add KiCad CLI pixel-diff as a Phase 10 blocker; that belongs to Phase 13.
</risk_flags>
