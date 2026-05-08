# Milestones

## v2.0 KiCad Schematic Web Interop (Shipped: 2026-05-08)

**Phases completed:** 8 phases, 28 plans, 40 tasks

**Key accomplishments:**

- Shared KiCad document primitive types with backward-compatible symbol exports and public entrypoint regression tests
- Shared KiCad CST helpers for UUID, color, optional booleans, direct child lookup and unknown entry preservation tests
- KiCad document root detection for symbol libraries and schematics with symbol parser routed through the shared contract
- `.kicad_sch` 根元数据解析、初始 Schematic IR 投影和 MY-STM32 fixture 回归测试
- Embedded `lib_symbols` reuse existing Symbol AST/IR while root schematic symbols become independent instance AST/IR entries
- Wires, buses, labels, junctions, sheets, sheet pins and sheet instances are now typed AST/IR data
- Source-preserving `.kicad_sch` serializer with token-equivalent formatted round-trip tests
- 建立 SVG 与 PixiJS 共用的原理图布局、bounds 和坐标变换基础。
- 复用既有 Symbol IR SVG 绘制逻辑，将原理图中的 symbol instance 投影到 SVG。
- 补齐 wire、bus、junction、no-connect、labels 和 sheets 的 SVG 只读投影。
- 新增原理图 PixiJS 只读画布，并把 SVG/PixiJS 原理图预览接入 Web 工作台。
- 建立原理图编辑命令、引用、诊断和不可变 IR 更新基础。
- 把原理图元件坐标和属性编辑从 `SchematicIR` 安全物化回 `.kicad_sch` CST。
- 把 wire、bus、label、junction、no-connect 与 bus-entry 的受支持编辑写回 KiCad `pts`/`at`/文本字段。
- 把原理图编辑命令接入 Vue/PixiJS 工作台、Inspector 和 `.kicad_sch` 导出路径。
- Safe schematic parse diagnostics with resource limits, validation parse options and centralized SVG text/URL sanitization
- PixiJS schematic scene split into static, connectivity and editor-control render groups with architecture handoff
- Chinese support matrix, architecture/security handoff and full Phase 14 verification for schematic interop scale readiness

---
