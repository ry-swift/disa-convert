---
phase: 14
slug: scale-security-and-product-handoff
status: approved
nyquist_compliant: true
wave_0_complete: true
created: 2026-05-08
validated: 2026-05-08
requirements: [SSEC-01, SSEC-02, SSEC-03, SSEC-04]
---

# Phase 14 Validation Strategy

## Validation Architecture

Phase 14 的验证重点是安全、规模化渲染和交付文档。外部 `.kicad_sch` 输入必须在 tokenizer 或渲染前被大小、嵌套深度、token 数量和文本/URL 边界约束保护；大原理图渲染必须保持 IR-first，并分离静态符号、连接 overlay 和编辑控制层。

## Requirement Coverage

| Requirement | Validation Evidence |
|-------------|---------------------|
| SSEC-01 | `tests/kicad-schematic-security.test.ts` 覆盖 oversized、deep nesting、token flooding 和 stable safe diagnostics。 |
| SSEC-02 | `tests/svg-schematic-renderer.test.ts` 与 `src/web/render/svg-utils.ts` 覆盖 SVG 文本、属性和 URL whitelist。 |
| SSEC-03 | `tests/schematic-canvas-interaction.test.ts` 覆盖 PixiJS static/connectivity/controls render groups，文档记录大图渲染策略。 |
| SSEC-04 | support matrix 和 edit-command guardrails 明确未知 KiCad 节点 read-only，除非受支持命令显式拥有。 |

## Commands

- `npm run typecheck`
- `npm test -- tests/kicad-schematic-security.test.ts`
- `npm test -- tests/svg-schematic-renderer.test.ts tests/schematic-canvas-interaction.test.ts`
- `npm test`
- `npm run build`
- `npm run build:web`
- `npm run validate:schematic -- --no-require-kicad-cli --report .planning/validation/schematic-roundtrip-report.json`

## Acceptance Gates

- [x] Malformed、oversized 和 excessively deep schematic 输入产生 safe diagnostics。
- [x] SVG 输出统一经过 shared escaping 和 URL whitelist。
- [x] PixiJS schematic canvas 将 static symbol bodies、connectivity overlays 和 editor controls 分层。
- [x] Documentation 说明支持矩阵、未知节点策略和 validation workflow。
- [x] 全量测试、构建、Web 构建和 schematic validation 通过。

## Residual Risks

- 当前缺少多 sheet 高容量 fixture benchmark；Phase 14 已建立结构性分层和文档策略，后续 milestone 可补真实大图性能基准。
- Backend upload queue、tenant rate limiting 和 API-level abuse controls 不属于本 library/frontend 阶段。
