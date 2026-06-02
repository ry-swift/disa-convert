# KiCad Web Interop Renderer

## What This Is

这是一个面向 Web EDA 和桌面 EDA 集成场景的 KiCad 文件互操作项目，目标是把 KiCad `.kicad_sym` 符号库和 `.kicad_sch` 原理图在 Web 端高保真还原，并允许用户在 Web 端编辑后导出 KiCad 可识别、可打开、可渲染的原生文件。

项目正在从单一 Web 工作台演进为可复用的互操作工具包：同一套 TypeScript S-expression、AST、Domain IR 和 serializer 核心应同时服务浏览器、Web Worker、Node CLI、PC 端软件 sidecar/插件调用和后续服务端批处理。

系统以 KiCad S-expression CST、Typed AST 和 Domain IR 作为唯一真相。当前生产实现仍是 TypeScript；v3.0 会在独立 C++20 core 中重建同一语义合同，并在 parity gate 通过前继续把 TypeScript 作为 oracle 和默认 provider。SVG、PixiJS、DOM、X6 或未来的交互画布都只是同一份 KiCad Domain IR 的投影，不能成为持久化数据源。

## Core Value

任意受支持的 KiCad 符号库、KiCad 原理图和 KiCad-like 符号方言都能通过同一份 IR 在 Web 端和 PC 端安全转换、验证、渲染和导出，并且受支持的导出结果能无语义丢失地回到目标软件中打开、校验和渲染。

## Current State

**Latest completed milestone:** v2.2 Universal Symbol Dialect Toolkit, shipped 2026-05-21.
**Active milestone:** v3.0 C++ Core Reimplementation.

**Milestone status:**

- v2.0 phases: 8/8 complete.
- v2.0 plans: 28/28 complete.
- v2.0 requirements: 35/35 satisfied.
- v2.0 audit: PASS, see `.planning/milestones/v2.0-MILESTONE-AUDIT.md`.
- v2.1 focus: reduce Web initial payload risk, eliminate PixiJS interaction redraw churn, and add reproducible performance budgets for symbol/schematic render paths.
- v2.2 phases: 8/8 complete.
- v2.2 plans: 22/22 complete.
- v2.2 requirements: 25/25 satisfied.
- v2.2 audit: PASS, see `.planning/milestones/v2.2-MILESTONE-AUDIT.md`.
- v2.2 shipped a cross-platform core SDK + CLI + Web adapter, `gsch_symbol_lib` dialect support, Node API parser boundary, PC sidecar contract and DISA semantic round-trip gate.
- Full v2.0 roadmap and requirements are archived in `.planning/milestones/v2.0-ROADMAP.md` and `.planning/milestones/v2.0-REQUIREMENTS.md`.
- Full v2.2 roadmap and requirements are archived in `.planning/milestones/v2.2-ROADMAP.md` and `.planning/milestones/v2.2-REQUIREMENTS.md`.
- v3.0 active roadmap and requirements live in `.planning/ROADMAP.md` and `.planning/REQUIREMENTS.md`.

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
- 纯 TypeScript SDK package boundary、ESM/CJS/types exports 和 package boundary regression guards 已建立 — v2.2 Phase 16.
- `gsch_symbol_lib` 已作为 KiCad-like symbol dialect 接入 registry，`4xxx` 和 `74xGxx` 可导入到 `SymbolLibraryIR` 并导出回目标文本格式 — v2.2 Phase 17.
- Web 符号工作台通过 format registry 暴露 GSch 导入/导出，支持无扩展名上传、粘贴文本导入、source filename 继承、文本预览/复制/下载 — v2.2 Phase 18/21.
- Node CLI / PC sidecar contract 已覆盖 `import`、`export`、`convert`、`inspect`、`validate`，并支持 stdin/stdout、文件路径和结构化 diagnostics — v2.2 Phase 19.
- Node API + worker parser boundary 已建立，Web 在配置 API base 时走后端解析/导出，小文件 fallback 保持受控 — v2.2 Phase 22.
- `4xxx.kicad_sym` 通过 DISA JSON/XML 回转到 KiCad native 或 GSch 时保持受支持 `SymbolLibraryIR` 语义，四条 route 的 `semanticChangeCount` 为 0 — v2.2 Phase 23.

## Current Milestone: v3.0 C++ Core Reimplementation

**Goal:** 在不推倒现有 TypeScript 生产实现的前提下，重建 C++20 core，并通过 native CLI/API、C ABI 和 WASM provider 逐步达到与 TypeScript SDK 的严格语义 parity。

**Target features:**

- `cpp/` C++20/CMake 子树、CTest/GoogleTest、native CLI、C ABI facade 和 Emscripten/embind bridge。
- S-expression CST、symbol/schematic AST/IR、dialect registry、serializer、semantic diff、DISA JSON/XML import/export 的 C++ 追平。
- `cpp-native` / `cpp-wasm` provider 接入 Node API/Web feature flag，但在 parity gate 前保持非默认。
- release matrix、性能/安全门禁、维护手册和回滚方案。

## Active Work

Phase 24 C++ Architecture And Migration Baseline is complete. Next active planning target is Phase 25 S-expression CST Parser/Printer.

## Requirements

v3.0 requirements are tracked in `.planning/REQUIREMENTS.md`. v2.2 requirements are archived in `.planning/milestones/v2.2-REQUIREMENTS.md`.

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
| 新增 KiCad-like 文本格式采用 dialect adapter，不 fork KiCad parser | `4xxx` / `74xGxx` 与 `.kicad_sym` 主要差异在根节点和少量关键字，复用 CST/AST/IR 能降低回归风险 | Good |
| PC 端优先通过 SDK/CLI/sidecar 调用，不优先做 native in-process 插件 | 文本转换任务适合进程边界，跨 Windows/macOS/Linux 分发和故障隔离更可控；原生动态库可作为后续增强 | Good |
| DISA round-trip gate 以受支持 `SymbolLibraryIR` 语义为准，不承诺字节级或纯 canonical 对象池无损 | DISA 不能保存 KiCad source CST/格式细节；项目 `KicadSymbolIr` 扩展可保存本项目支持的语义 | Good |
| Node API parser boundary 用 worker/provider contract 隔离重型解析 | Web 入口保持轻量，后端可统一 import/export/validate、资源限制和 provider 评估 | Good |
| v3.0 C++ provider 先作为并行实现和 oracle candidate，不直接替换 TypeScript 默认 provider | C++ 重写跨 parser、IR、serializer、DISA、CLI、WASM 多层合同，必须先通过 parity gate 再 cutover | Active |

## Evolution

This document evolves at phase transitions and milestone boundaries.

After each new milestone:

1. Review whether "What This Is" and Core Value still match the shipped product.
2. Move shipped requirements into Validated Capabilities.
3. Define a small Active Work section for the next milestone only.
4. Keep Future Candidates explicit so PCB、footprint、collaboration、simulation and backend service work do not leak into schematic interop maintenance.

---
*Last updated: 2026-06-02 after starting v3.0 C++ Core Reimplementation milestone*
