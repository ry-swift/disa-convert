# Project Retrospective

*A living document updated after each milestone. Lessons feed forward into future planning.*

## Milestone: v2.2 — Universal Symbol Dialect Toolkit

**Shipped:** 2026-05-21  
**Phases:** 8 | **Plans:** 22 | **Sessions:** multiple GSD phase/quick-task sessions

### What Was Built

- Pure TypeScript SDK/package boundary for KiCad symbol/schematic parsing, diagnostics and artifact export.
- `gsch_symbol_lib` dialect registry adapter for `4xxx` and `74xGxx`, including Web no-extension upload/paste import and text export.
- Node CLI / PC sidecar contract with machine-readable stdout JSON, explicit stderr diagnostics, file/stdin/stdout modes and PC integration docs.
- Node API + worker parser boundary with provider evaluation hooks and production Web parser-import guardrails.
- Release matrix covering SDK, CLI, Web, PC sidecar, DISA fixtures and KiCad schematic preservation.
- `4xxx.kicad_sym` DISA JSON/XML semantic round-trip gate using the project `KicadSymbolIr` extension.

### What Worked

- Keeping KiCad Symbol IR as the source of truth made KiCad native, GSch, DISA and Web exports converge through shared SDK helpers instead of duplicated UI logic.
- Release matrix tests caught cross-surface regressions early because CLI, Web, API and fixture compatibility were exercised together.
- Precise `.gitignore` exceptions for test sources avoided force-adding ignored files while keeping test artifacts, coverage and local planning scratch ignored.

### What Was Inefficient

- Milestone v2.2 expanded after initial Phase 16-20 completion, so older audit text became stale and needed a second audit pass after Phase 21-23.
- `audit-open` in `gsd-tools.cjs` currently fails with `output is not defined`; the audit had to be run through the underlying library.
- DISA “strict round-trip” wording was too broad until the guarantee was narrowed to supported `SymbolLibraryIR` semantic parity through `KicadSymbolIr`.

### Patterns Established

- Release gate reports should separate byte, canonical and semantic gates; only blocking diagnostics and semantic changes should block when the format cannot preserve source text.
- Per-symbol DISA artifacts should be validated as output sets, not assumed to map one aggregate file per source library.
- API/native export paths must block pure-IR KiCad native export when source skeleton preservation is required.

### Key Lessons

1. Cross-format guarantees need an explicit semantic boundary before implementation names like “strict” enter release docs.
2. Source-preserving formats and interchange formats should report different fidelity dimensions instead of forcing a single pass/fail value.
3. Milestone audits should be refreshed after late inserted phases, even if an earlier audit passed.

### Cost Observations

- Model mix: not measured for this local milestone.
- Sessions: multiple GSD phase executions plus quick follow-up.
- Notable: final `release:matrix` provided high confidence because it covered package build, full tests, PC sidecar, Web production build and CLI smoke in one command.

---

## Cross-Milestone Trends

### Process Evolution

| Milestone | Sessions | Phases | Key Change |
|-----------|----------|--------|------------|
| v2.0 | multiple | 8 | Established schematic IR, rendering, editing, NetGraph and validation as a coherent KiCad Web interop loop. |
| v2.2 | multiple | 8 | Converted the Web interop core into a cross-platform SDK/CLI/API toolkit with dialect and release gates. |

### Cumulative Quality

| Milestone | Tests | Coverage | Zero-Dep Additions |
|-----------|-------|----------|-------------------|
| v2.0 | schematic validation and render tests | Parser/serializer/renderer/NetGraph/CLI oracle | TypeScript equivalent analyzer used while Python analyzer remains future work. |
| v2.2 | 29 files / 220 tests in final release matrix | SDK/CLI/Web/API/DISA/GSch/security gates | No production dependency added during the final DISA wording convergence. |

### Top Lessons

1. Treating IR as the only business truth keeps UI, CLI, API and interchange formats aligned.
2. Format adapters should preserve unknown/source details where possible and emit explicit diagnostics where they cannot.
3. Release matrices are more useful when they assert user-visible cross-surface flows, not just unit-level parser behavior.
