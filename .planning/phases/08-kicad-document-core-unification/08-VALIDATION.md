---
phase: 08
slug: kicad-document-core-unification
status: approved
nyquist_compliant: true
wave_0_complete: true
created: 2026-05-06
validated: 2026-05-08
requirements: [KDOC-01, KDOC-02, KDOC-03, KDOC-04]
---

# Phase 08 Validation Strategy

## Validation Architecture

Phase 08 的验证重点是确保 `.kicad_sym` 与 `.kicad_sch` 的共享文档核心只抽取通用 KiCad S-expression 能力，不改变既有符号解析、导出和编辑行为。

## Requirement Coverage

| Requirement | Validation Evidence |
|-------------|---------------------|
| KDOC-01 | `parseKicadDocumentRoot` 同时识别 `kicad_symbol_lib` 和 `kicad_sch` 根节点，symbol parser 继续通过既有测试。 |
| KDOC-02 | `document-types.ts` 与 `cst-utils.ts` 覆盖坐标、点列、stroke、fill、effects、uuid、boolean flags 等公共 KiCad primitive。 |
| KDOC-03 | `UnknownKiCadEntry.source` 保留 CST 来源，`collectUnknownEntries` 测试覆盖未来未知节点保留。 |
| KDOC-04 | 既有 serializer/printer 回归测试验证数值格式、sourceText 保真和字符串转义未退化。 |

## Commands

- `npm run typecheck`
- `npm test -- tests/kicad-document-core.test.ts`
- `npm test`

## Acceptance Gates

- [x] `.kicad_sym` parser/export/edit 相关测试继续通过。
- [x] 共享 document core 不把 renderer、DOM 或 PixiJS 状态引入 KiCad AST/IR。
- [x] 未知 KiCad 节点在未编辑路径中保留 CST 来源。
- [x] `npm run typecheck` 和全量 `npm test` 通过。

## Sign-Off

Phase 08 已在 `08-VERIFICATION.md` 中通过，2026-05-08 复跑全量回归时仍保持通过。
