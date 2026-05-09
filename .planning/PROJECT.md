# KiCad Web Interop Renderer

## What This Is

这是一个面向 Web EDA 和桌面 EDA 集成场景的 KiCad 文件互操作项目，目标是把 KiCad `.kicad_sym` 符号库和 `.kicad_sch` 原理图在 Web 端高保真还原，并允许用户在 Web 端编辑后导出 KiCad 可识别、可打开、可渲染的原生文件。

项目正在从单一 Web 工作台演进为可复用的互操作工具包：同一套 TypeScript S-expression、AST、Domain IR 和 serializer 核心应同时服务浏览器、Web Worker、Node CLI、PC 端软件 sidecar/插件调用和后续服务端批处理。

系统以 TypeScript 实现的 KiCad S-expression CST、Typed AST 和 Domain IR 作为唯一真相。SVG、PixiJS、DOM、X6 或未来的交互画布都只是同一份 KiCad Domain IR 的投影，不能成为持久化数据源。

## Core Value

任意受支持的 KiCad 符号库、KiCad 原理图和 KiCad-like 符号方言都能通过同一份 IR 在 Web 端和 PC 端安全转换、验证、渲染和导出，并且受支持的导出结果能无语义丢失地回到目标软件中打开、校验和渲染。

## Current State

**Latest completed milestone:** v2.1 Web Performance Optimization, completed 2026-05-08 and ready for formal archival.
**Active milestone:** v2.2 Universal Symbol Dialect Toolkit, started 2026-05-09.

**Milestone status:**

- v2.0 phases: 8/8 complete.
- v2.0 plans: 28/28 complete.
- v2.0 requirements: 35/35 satisfied.
- v2.0 audit: PASS, see `.planning/milestones/v2.0-MILESTONE-AUDIT.md`.
- v2.1 focus: reduce Web initial payload risk, eliminate PixiJS interaction redraw churn, and add reproducible performance budgets for symbol/schematic render paths.
- v2.2 focus: turn the existing KiCad/DISA export logic into a cross-platform core SDK + CLI + Web adapter, then add the `gsch_symbol_lib` KiCad-like symbol dialect used by the `4xxx` and `74xGxx` fixtures.
- Full v2.0 roadmap and requirements are archived in `.planning/milestones/v2.0-ROADMAP.md` and `.planning/milestones/v2.0-REQUIREMENTS.md`.

## Validated Capabilities

- `.kicad_sym` 可以进入通用 S-expression CST，并映射为 KiCad Symbol AST / Symbol IR — v1.0 symbol foundation.
- Web 端可以基于 Symbol IR 生成 SVG/PixiJS 投影，并支持样例 TLP250 的基础查看、编辑和导出 — v1.0 symbol foundation.
- 编辑后的 `.kicad_sym` 可以通过当前 TypeScript parser 重新解析，并保留目标属性、pin 和图元修改 — v1.0 symbol export loop.
- `.kicad_sym` 和 `.kicad_sch` 共享 KiCad Document Core，包含共享 primitive、CST helper、root kind contract 和未知节点保留策略 — v2.0 Phase 8.
- `.kicad_sch` 支持导入、Typed AST、Schematic IR、embedded `lib_symbols` 复用和不编辑时的保真回写 — v2.0 Phase 9.
- 原理图符号实例、wire、bus、junction、no-connect、labels 和 sheets 可通过 SVG 与 PixiJS 渲染，且只消费 `SchematicIR` — v2.0 Phase 10.
- Web 端原理图元件、属性、连线、标签和结点通过 IR-backed 编辑命令完成，并可物化回 `.kicad_sch` — v2.0 Phase 11.
- DISA SymbolPackage `.xml.dsym` / `.json.dsym` 可导入 canonical model、转换为 `SymbolIR` 并导出 XML/JSON DSYM — v2.0 Phase 11.1.
- `SchematicIR` 可推导 NetGraph，并对视觉编辑后的 KiCad 连接语义进行诊断和快照差异比较 — v2.0 Phase 12.
- 导出的 `.kicad_sch` 可通过 TypeScript parser、serializer、renderer、NetGraph、equivalent analyzer 和 KiCad CLI 10.0.1 验证 — v2.0 Phase 13.
- 原理图输入安全限制、SVG/URL sanitization、大图 PixiJS 分层策略、中文支持矩阵和架构文档已经建立 — v2.0 Phase 14.

## Active Work

### v2.2 Universal Symbol Dialect Toolkit

Phase 16-20 turn the current Web-only export surface into a reusable conversion toolkit. The milestone keeps the existing KiCad IR as the only business truth, and adds a format dialect layer so KiCad native files, DISA DSYM, JSON/SVG projections, and the PC software's `gsch_symbol_lib` text format can share parsing, validation and export guardrails.

Primary outcomes:

- Extract a pure TypeScript core SDK that has no Vue、PixiJS、DOM 或 Node 文件系统依赖，供浏览器、Worker、Node、桌面 sidecar 和后续服务端复用。
- Add a declarative symbol dialect registry, first-class `gsch_symbol_lib` parser/serializer support, and fixtures for `4xxx` / `74xGxx`.
- Provide stable public APIs for import/export/diagnostics and a Node CLI contract that PC software can call on Windows、macOS 和 Linux.
- Keep `.kicad_sym` / `.kicad_sch` / DISA / JSON / SVG behavior intact while adding the new dialect.
- Establish release, compatibility and regression gates before treating the toolkit as an embeddable dependency.

## Requirements

Active v2.2 requirements are tracked in `.planning/REQUIREMENTS.md`:

- SDK-01: pure cross-runtime core package boundary.
- SDK-02: stable public import/export API with explicit diagnostics.
- DIALECT-01: symbol dialect registry for KiCad-like text formats.
- DIALECT-02: `gsch_symbol_lib` import/export compatibility for `4xxx` and `74xGxx`.
- WEB-01: Web workbench can expose the new dialect without duplicating export logic.
- CLI-01: PC software can call a documented cross-platform CLI contract.
- QA-01: fixture, round-trip, semantic diff and packaging regression gates.
- SEC-01: resource limits and unsafe output guardrails remain enforced across all hosts.

## Future Candidates

- `.kicad_pcb` board import、render、edit。
- `.kicad_mod` footprint geometry import、render、edit。
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model。
- Full SPICE simulation and ERC replacement。
- Backend upload queue、tenant rate limiting and API-level abuse controls。
- Multi-sheet high-volume schematic benchmark fixtures。
- True Python kicad-happy analyzer integration once the runtime standardizes on Python 3.10+。
- Native C/C++ dynamic library embedding, if the target PC product later requires in-process integration instead of process-level CLI/sidecar integration.
- Additional KiCad-like dialects after the `gsch_symbol_lib` adapter proves the registry contract.

## Context

- KiCad 6+ `.kicad_sch` 使用 S-expression 根节点 `kicad_sch`，典型结构包含 `version`、`generator`、`uuid`、`paper`、`lib_symbols`、wire/bus/junction/labels、symbol instances、sheet/sheet_instances 和 embedded fonts。
- 当前仓库已有 `MY-STM32/MY-STM32.kicad_sch` 作为原理图样例，validation report 显示 parser、serializer、renderer、NetGraph、equivalent analyzer 和 KiCad CLI 阶段全部通过。
- KiCad CLI 当前可用路径是 `/Users/renyuxiao/.local/bin/kicad-cli`，版本为 `10.0.1`。
- 真实 Python kicad-happy analyzer 尚未接入；v2.0 使用已验收的 TypeScript equivalent analyzer 满足 semantic extraction 需求。
- 新增样例 `4xxx` 和 `74xGxx` 是大文件 ASCII S-expression 文本，根节点为 `gsch_symbol_lib`，内部主体仍大量复用 KiCad `symbol`、`property`、`pin`、`rectangle`、`polyline`、`arc`、`circle`、`effects`、`stroke`、`fill` 等结构。
- 当前代码的 `parseKicadDocumentRoot` 只识别 `kicad_symbol_lib` 与 `kicad_sch`，因此 v2.2 的核心变更点是把“根节点/关键字差异”抽成 dialect adapter，而不是复制 KiCad symbol parser。

## Constraints

- **格式兼容**: `.kicad_sym` 和 `.kicad_sch` 必须按 KiCad S-expression 语义解析和生成，不能用正则或画布状态拼接文件。
- **IR first**: KiCad Domain IR 是唯一业务真相，SVG、PixiJS、X6、DOM 和编辑 overlay 只能从 IR 派生。
- **无损保留**: 已知字段进入 typed AST/IR；未知字段和未来 KiCad 节点必须保留 CST 并随回写保留，不能静默丢弃。
- **数值精度**: 坐标和尺寸使用 mm，导出时遵循 KiCad 常用的四位小数规整，避免拖拽浮点噪声污染文件。
- **连接语义**: 原理图编辑不能只保证视觉连线，必须通过 NetGraph 验证 pin endpoint、wire、junction、label 和 sheet pin 的 KiCad 连接语义。
- **验证闭环**: 重要阶段必须通过 TypeScript round-trip、KiCad CLI 打开/导出 SVG、kicad-happy schematic analyzer 或等价检查验证。
- **安全边界**: 外部 KiCad 文件、嵌入文本、URL、SVG 输出、大文件和未知节点都必须经过大小限制、转义和导出 guardrail。
- **方言隔离**: KiCad native、DISA 和 PC 软件方言只能通过显式 adapter 互转，不能在核心 IR 中混入某个外部格式专属字段。
- **跨端一致**: Web、CLI、PC sidecar 和未来服务端必须调用同一核心 API；任何宿主专属逻辑只能存在于薄适配层。

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| KiCad S-expression CST 作为所有 KiCad 文档的最低保真层 | `.kicad_sym` 和 `.kicad_sch` 都是 S-expression，CST 是未知字段无损保留的基础 | Good |
| Symbol IR 与 Schematic IR 分离，但共享 KiCad Document Core | 符号定义和原理图实例语义不同，强行合并会混淆 source of truth | Good |
| `.kicad_sch` 中的 `lib_symbols` 复用现有 symbol parser/renderer | 避免重复实现符号图元，确保 symbol 与 schematic 使用同一渲染基准 | Good |
| 原理图编辑必须引入 NetGraph，不允许只做视觉拖拽 | KiCad 原理图的核心是连接语义，视觉正确但 net 错误不可接受 | Good |
| KiCad CLI 是黄金渲染源，TypeScript equivalent analyzer 是当前语义分析基线 | CLI 验证 KiCad 可读可渲染；equivalent analyzer 在 Python kicad-happy 接入前提供稳定 components/nets/pins 检查 | Good |
| DISA XML `.xml.dsym` 是主互操作格式，JSON `.json.dsym` 保留为调试格式 | XML 是外部互操作主交付物；JSON 更适合开发检查和对象池调试 | Good |
| Web-only 构造默认禁止导出到 KiCad 文件 | KiCad 文件表达不了的内容不能静默丢失或伪装成合法电路 | Good |
| 新增 KiCad-like 文本格式采用 dialect adapter，不 fork KiCad parser | `4xxx` / `74xGxx` 与 `.kicad_sym` 主要差异在根节点和少量关键字，复用 CST/AST/IR 能降低回归风险 | Planned |
| PC 端优先通过 SDK/CLI/sidecar 调用，不优先做 native in-process 插件 | 文本转换任务适合进程边界，跨 Windows/macOS/Linux 分发和故障隔离更可控；原生动态库可作为后续增强 | Planned |

## Evolution

This document evolves at phase transitions and milestone boundaries.

After each new milestone:

1. Review whether "What This Is" and Core Value still match the shipped product.
2. Move shipped requirements into Validated Capabilities.
3. Define a small Active Work section for the next milestone only.
4. Keep Future Candidates explicit so PCB、footprint、collaboration、simulation and backend service work do not leak into schematic interop maintenance.

---
*Last updated: 2026-05-09 after starting v2.2 Universal Symbol Dialect Toolkit milestone*
