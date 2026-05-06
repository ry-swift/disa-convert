---
phase: 09
slug: schematic-parser-and-lossless-round-trip
status: draft
nyquist_compliant: true
wave_0_complete: true
created: 2026-05-06
---

# Phase 09 — Validation Strategy

> Per-phase validation contract for feedback sampling during execution.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | Vitest |
| **Config file** | `vitest.config.ts` |
| **Quick run command** | `npm test -- tests/kicad-schematic.test.ts` |
| **Full suite command** | `npm test` |
| **Estimated runtime** | ~5 seconds |

---

## Sampling Rate

- **After every task commit:** Run `npm test -- tests/kicad-schematic.test.ts` once the file exists; before it exists, run `npm run typecheck`.
- **After every plan wave:** Run `npm test`.
- **Before `$gsd-verify-work`:** `npm run typecheck` and `npm test` must both be green.
- **Max feedback latency:** 10 seconds.

---

## Per-Task Verification Map

| Task ID | Plan | Wave | Requirement | Threat Ref | Secure Behavior | Test Type | Automated Command | File Exists | Status |
|---------|------|------|-------------|------------|-----------------|-----------|-------------------|-------------|--------|
| 09-01-01 | 01 | 1 | SCH-01 | T-09-01-01 | Unsupported roots remain rejected by document root parser | type/unit | `npm run typecheck` | ✅ | ⬜ pending |
| 09-01-02 | 01 | 1 | SCH-01 | T-09-01-02 | Root metadata and unknown entries are parsed without dropping source CST | unit | `npm test -- tests/kicad-schematic.test.ts` | ✅ | ⬜ pending |
| 09-02-01 | 02 | 2 | SCH-02 | T-09-02-01 | `lib_symbols` reuse symbol parser instead of duplicate parsing | unit | `npm test -- tests/kicad-schematic.test.ts` | ✅ | ⬜ pending |
| 09-02-02 | 02 | 2 | SCH-03 | T-09-02-02 | Symbol instance UUID and pin UUID mappings are preserved | unit | `npm test -- tests/kicad-schematic.test.ts` | ✅ | ⬜ pending |
| 09-03-01 | 03 | 3 | SCH-04 | T-09-03-01 | Connectivity nodes preserve UUID, geometry, stroke and unknown entries | unit | `npm test -- tests/kicad-schematic.test.ts` | ✅ | ⬜ pending |
| 09-03-02 | 03 | 3 | SCH-05 | T-09-03-02 | Sheet path/page and sheet pin identity are preserved | unit | `npm test -- tests/kicad-schematic.test.ts` | ✅ | ⬜ pending |
| 09-04-01 | 04 | 4 | SCH-01..SCH-05 | T-09-04-01 | Unedited serialization returns source text and future tokens remain present | unit | `npm test -- tests/kicad-schematic.test.ts` | ✅ | ⬜ pending |
| 09-04-02 | 04 | 4 | SCH-01..SCH-05 | T-09-04-02 | Full project tests prove symbol behavior did not regress | integration | `npm test` | ✅ | ⬜ pending |

*Status: ⬜ pending · ✅ green · ❌ red · ⚠️ flaky*

---

## Wave 0 Requirements

Existing infrastructure covers all phase requirements:

- [x] `vitest.config.ts` exists.
- [x] `npm run typecheck` exists.
- [x] `npm test` exists.
- [x] `MY-STM32/MY-STM32.kicad_sch` exists.

---

## Manual-Only Verifications

All Phase 9 behaviors have automated verification. KiCad CLI validation is intentionally deferred to Phase 13.

---

## Validation Sign-Off

- [x] All tasks have `<automated>` verify commands or Wave 0 dependencies.
- [x] Sampling continuity: no 3 consecutive tasks without automated verify.
- [x] Wave 0 covers all required test infrastructure.
- [x] No watch-mode flags.
- [x] Feedback latency target < 10s.
- [x] `nyquist_compliant: true` set in frontmatter.

**Approval:** approved 2026-05-06
