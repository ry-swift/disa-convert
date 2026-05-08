---
phase: 13-kicad-round-trip-validation-harness
type: validation-strategy
status: approved
nyquist_compliant: true
wave_0_complete: true
created: 2026-05-08
validated: 2026-05-08
requirements: [SVAL-01, SVAL-02, SVAL-03, SVAL-04, SVAL-05]
---

# Phase 13 Validation Strategy

## Validation Architecture

Phase 13 采用三层验证：

1. **Pure API tests**：Vitest 直接验证 `src/kicad/schematic-validation.ts` 的 parser、serializer、renderer callback、NetGraph、equivalent analyzer 和失败归因。
2. **Script smoke**：`npm run validate:schematic -- --no-require-kicad-cli --report <tmp>` 生成 CI 可消费 JSON，证明脚本可在无 KiCad 环境运行。
3. **Local KiCad oracle**：本机 `kicad-cli 10.0.1` 可执行时，脚本运行 `sch export svg` 验证导出文件可被 KiCad CLI 读取和渲染。

## Requirement Coverage Matrix

| Requirement | Validation Evidence |
|-------------|---------------------|
| SVAL-01 | `createKicadSchematicRoundTripReport` 对导出 `.kicad_sch` 文本执行 parser/serializer/reparse。 |
| SVAL-02 | 编辑后 materialize 的 schematic 重新 parse，并断言坐标/属性/连接结构保留。 |
| SVAL-03 | `scripts/validate-kicad-schematic-roundtrip.mjs` 调用 KiCad CLI `sch export svg`，记录版本、输出和失败域。 |
| SVAL-04 | TypeScript equivalent analyzer 从 `SchematicIR` 与 `NetGraph` 提取 components 和 nets。 |
| SVAL-05 | Report stages 使用 `parser`、`serializer`、`renderer`、`netgraph`、`kicad-cli`、`analyzer` failure domain。 |

## Commands

- `npm run typecheck`
- `npm test -- tests/kicad-schematic-validation.test.ts`
- `npm test`
- `npm run build`
- `npm run validate:schematic -- --no-require-kicad-cli --report .planning/validation/schematic-roundtrip-report.json`

## Exit Criteria

- 所有新增和既有测试通过。
- Web build 不因 Node-only runner 受影响。
- JSON report 中每个 fixture 都包含 stage 列表和 equivalent analyzer summary。
- KiCad CLI 可用时至少输出一个 SVG；不可用且未 require 时报告 `skipped`。
