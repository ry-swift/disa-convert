---
phase: 12
slug: netgraph-connectivity-semantics
status: approved
nyquist_compliant: true
wave_0_complete: true
created: 2026-05-08
validated: 2026-05-08
requirements: [NET-01, NET-02, NET-03, NET-04]
---

# Phase 12: NetGraph Connectivity Semantics - Validation

## Validation Strategy

Phase 12 的验证重点是“从目标倒推”：只要 `SchematicIR` 发生受支持编辑，系统必须能重新推导 NetGraph，并用稳定诊断阻止明显破坏 KiCad 连接语义的导出。

## Requirement Coverage

| Requirement | Validation |
|-------------|------------|
| NET-01 | `deriveSchematicNetGraph` 从 pin endpoints、wires、junctions、labels、sheet pins/no-connect 推导 nets。 |
| NET-02 | 编辑后重新推导 NetGraph，并通过诊断报告 floating、ambiguous、no-connect conflict。 |
| NET-03 | NetGraph pin 节点保留 symbol instance id、symbol uuid、pin number、pin uuid 和 path instance。 |
| NET-04 | 稳定 snapshot/diff fixture 可作为 Phase 13 与 KiCad/kicad-happy 对比输入。 |

## Required Commands

- `npm run typecheck`
- `npm test -- tests/kicad-schematic-netgraph.test.ts`
- `npm test -- tests/kicad-schematic-edit.test.ts`
- `npm test`

## Acceptance Gates

- 新增 NetGraph API 从 `src/index.ts` 可导入。
- `MY-STM32.kicad_sch` 可推导出至少一个包含 pin 和 wire 的 net。
- synthetic fixture 覆盖 pin-to-wire、junction、label 命名、no-connect conflict、sheet pin/hierarchical label。
- 编辑 wire endpoint 后 NetGraph snapshot 发生预期变化。
- 全量测试通过。

## Known Non-Goals

- 不要求 Phase 12 直接调用 KiCad CLI。
- 不要求多文件 hierarchical sheet 完整递归展开。
- 不要求替代 KiCad ERC。
