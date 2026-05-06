---
phase: 10
slug: schematic-rendering-pipeline
status: approved
nyquist_compliant: true
wave_0_complete: true
created: 2026-05-06
---

# Phase 10 — Validation Strategy

> Per-phase validation contract for feedback sampling during execution.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | Vitest |
| **Config file** | `vitest.config.ts` |
| **Quick run command** | `npm test -- tests/schematic-layout.test.ts tests/svg-schematic-renderer.test.ts` |
| **Full suite command** | `npm run typecheck && npm test` |
| **Estimated runtime** | ~15-30 seconds |

---

## Sampling Rate

- **After every task commit:** Run the relevant plan-local Vitest command from the task `<verify>` block.
- **After every plan wave:** Run `npm run typecheck && npm test`.
- **Before `$gsd-verify-work`:** Full suite must be green.
- **Max feedback latency:** 30 seconds for quick renderer/layout tests.

---

## Per-Task Verification Map

| Task ID | Plan | Wave | Requirement | Threat Ref | Secure Behavior | Test Type | Automated Command | File Exists | Status |
|---------|------|------|-------------|------------|-----------------|-----------|-------------------|-------------|--------|
| 10-01-01 | 01 | 1 | SRND-01, SRND-02 | T-10-01-01 | Renderer state remains derived from IR; no screen coordinates enter IR | unit | `npm test -- tests/schematic-layout.test.ts` | W0 | pending |
| 10-01-02 | 01 | 1 | SRND-01, SRND-02 | T-10-01-02 | Bounds fallback prevents blank/invalid viewport output | unit | `npm test -- tests/schematic-layout.test.ts` | W0 | pending |
| 10-02-01 | 02 | 2 | SRND-01, SRND-02 | T-10-02-01 | SVG text and attributes are escaped | unit | `npm test -- tests/svg-schematic-renderer.test.ts` | W0 | pending |
| 10-02-02 | 02 | 2 | SRND-01, SRND-02 | T-10-02-02 | Symbol instance rendering uses embedded Symbol IR rather than duplicated parser state | unit | `npm test -- tests/svg-schematic-renderer.test.ts` | W0 | pending |
| 10-03-01 | 03 | 3 | SRND-03 | T-10-03-01 | Schematic labels/sheets are escaped and rendered as read-only projection | unit | `npm test -- tests/svg-schematic-renderer.test.ts` | W0 | pending |
| 10-03-02 | 03 | 3 | SRND-03 | T-10-03-02 | Unsupported style details have stable fallback, not silent omission | unit | `npm test -- tests/svg-schematic-renderer.test.ts` | W0 | pending |
| 10-04-01 | 04 | 4 | SRND-04 | T-10-04-01 | PixiJS interaction state stays outside `SchematicIR` | unit | `npm test -- tests/schematic-viewport.test.ts` | W0 | pending |
| 10-04-02 | 04 | 4 | SRND-04 | T-10-04-02 | Selection ids match SVG/PixiJS stable schematic ids | unit/build | `npm run typecheck && npm test` | W0 | pending |

---

## Wave 0 Requirements

Existing infrastructure covers all phase requirements:

- [x] `vitest.config.ts` exists.
- [x] `npm test` already runs Vitest.
- [x] `tests/kicad-schematic.test.ts` provides fixture parsing and `SchematicIR` baseline.
- [x] `tests/svg-symbol-renderer.test.ts` provides SVG renderer regression style.

---

## Manual-Only Verifications

All Phase 10 required behaviors have automated verification. Browser inspection may be useful during execution, but it is not a required gate unless PixiJS rendering cannot be covered by pure helper tests.

---

## Validation Sign-Off

- [x] All tasks have `<automated>` verify or Wave 0 dependencies.
- [x] Sampling continuity: no 3 consecutive tasks without automated verify.
- [x] Wave 0 covers all missing references.
- [x] No watch-mode flags.
- [x] Feedback latency < 30s.
- [x] `nyquist_compliant: true` set in frontmatter.

**Approval:** approved 2026-05-06
