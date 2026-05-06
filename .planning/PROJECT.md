# KiCad Web Interop Renderer

## What This Is

这是一个面向 Web EDA 的 KiCad 文件互操作项目，目标是把 KiCad `.kicad_sym` 符号库和 `.kicad_sch` 原理图在 Web 端高保真还原，并允许用户在 Web 端编辑后导出 KiCad 可识别、可打开、可渲染的原生文件。

系统以 TypeScript 实现的 KiCad S-expression CST、Typed AST 和 Domain IR 作为唯一真相。SVG、PixiJS、DOM、X6 或未来的交互画布都只是同一份 KiCad Domain IR 的投影，不能成为持久化数据源。

当前已有 `.kicad_sym` 的解析、Symbol IR、Web 渲染、基础编辑和导出闭环；新里程碑在此基础上抽象通用 KiCad 文档互通内核，并实现 `.kicad_sch` 原理图导入、渲染、编辑、回写与验证。

## Core Value

任意受支持的 KiCad 符号库和原理图都能在 Web 端高保真渲染，并且 Web 编辑后的 `.kicad_sym` / `.kicad_sch` 能无语义丢失地回到 KiCad 中打开、校验和渲染。

## Current Milestone: v2.0 KiCad Schematic Web Interop

**Goal:** 基于现有 `.kicad_sym` 互通能力，建立通用 KiCad Web 互通内核，并实现 `.kicad_sch` 原理图在 Web 端导入、渲染、编辑、导出和 KiCad 端验证。

**Target features:**
- 抽象共享的 KiCad 文档核心层，复用 S-expression、坐标、样式、文本、属性和 UUID 处理。
- 支持 KiCad 6-10 `.kicad_sch` 的保真解析、未知节点保留和安全回写。
- 复用 `.kicad_sym` 符号定义渲染能力，在原理图中按实例位置、旋转、unit 和属性覆盖渲染符号实例。
- 渲染并编辑 wire、bus、junction、no_connect、label、global_label、hierarchical_label、sheet 和 sheet pin。
- 建立 NetGraph 语义层，确保 Web 端编辑后的连线在 KiCad 语义中真实连接。
- 用 KiCad CLI 和 kicad-happy 分析能力建立导出文件可打开、可渲染、网络语义一致的验证闭环。

## Requirements

### Validated

- ✓ `.kicad_sym` 可以进入通用 S-expression CST，并映射为 KiCad Symbol AST / Symbol IR — v1.0 symbol foundation
- ✓ Web 端可以基于 Symbol IR 生成 SVG/PixiJS 投影，并支持样例 TLP250 的基础查看、编辑和导出 — v1.0 symbol foundation
- ✓ 编辑后的 `.kicad_sym` 可以通过当前 TypeScript parser 重新解析，并保留目标属性、pin 和图元修改 — v1.0 symbol export loop
- ✓ 建立同时服务 `.kicad_sym` 和 `.kicad_sch` 的 KiCad Document Core，包含共享 primitive、CST helper 和 root kind contract — Phase 8
- ✓ 支持 `.kicad_sch` 的导入、Typed AST、Schematic IR 和不编辑时的保真回写 — Phase 9

### Active

- [ ] 支持原理图符号实例渲染，实例必须复用 `lib_symbols` 中的 Symbol IR，并正确处理位置、旋转、unit、body_style、属性覆盖和 pin UUID。
- [ ] 支持原理图连线、标签、结点、无连接标记、总线和层级页图元的 Web 端高保真渲染。
- [ ] 支持 Web 端对原理图元件、属性、连线和标签进行受控编辑，并把修改物化回 `.kicad_sch`。
- [ ] 建立 NetGraph 语义模型，验证 Web 编辑不会破坏 KiCad 的 pin-to-net、label 和层级连接语义。
- [ ] 建立 KiCad CLI 与 kicad-happy 辅助验证流程，证明导出的 `.kicad_sch` 可以回到 KiCad 中打开、渲染和分析。
- [ ] 对未知 KiCad 节点、未来版本字段、超大文件、恶意文本和 Web-only 构造建立导入/导出防线。

### Out of Scope

- PCB 布局编辑和 `.kicad_pcb` 互通 — 原理图互通稳定后再扩展到 PCB 几何与规则。
- footprint 几何编辑和 `.kicad_mod` 互通 — v2 只使用符号属性中的 footprint 引用，不编辑封装形状。
- 完整 SPICE 仿真和 ERC 规则引擎 — v2 可保留字段并提供基础语义检查，但不替代 KiCad ERC/SPICE。
- KiCad 5 legacy `.sch` 完整编辑 — kicad-happy 可用于分析 legacy schematic，但 Web 编辑闭环优先覆盖 KiCad 6+ `.kicad_sch`。
- 任意 Web 图形到 KiCad 的无损导出 — Web 编辑器只能创建 KiCad `.kicad_sch` 可表达的构造。
- 多人实时协同 CRDT/OT — v2 先保证单用户原理图互通与语义正确性。

## Context

- KiCad 6+ `.kicad_sch` 使用 S-expression 根节点 `kicad_sch`，典型结构包含 `version`、`generator`、`uuid`、`paper`、`lib_symbols`、wire/bus/junction/labels、symbol instances、sheet/sheet_instances 和 embedded fonts。
- 当前仓库已有 [MY-STM32/MY-STM32.kicad_sch](../MY-STM32/MY-STM32.kicad_sch) 作为第一批原理图样例，文件包含内嵌 `lib_symbols`、多个符号实例、wire、junction 和 `sheet_instances`。
- `.kicad_sch` 中的 `lib_symbols` 可以复用当前 `.kicad_sym` 的 symbol parser 和 renderer，但 schematic symbol instance 是独立概念，必须保留实例 UUID、pin UUID、project/path/reference/unit 等信息。
- 当前本机 `PATH` 中没有 `kicad-cli`；项目资料记录的可用 KiCad CLI 路径是 `/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli`，后续验证阶段需要显式配置。
- 当前系统 `python3` 是 3.9.6，kicad-happy 分析脚本使用 Python 3.10+ 类型语法；后续若要运行 analyzer，需要使用 Python 3.10+ 或修复运行环境。
- KiCad 官方格式资料来自 Context7 的 KiCad dev docs：`/websites/dev-docs_kicad`，重点参考 schematic 和 symbol S-expression 文件格式。

## Constraints

- **格式兼容**: `.kicad_sym` 和 `.kicad_sch` 必须按 KiCad S-expression 语义解析和生成，不能用正则或画布状态拼接文件。
- **IR first**: KiCad Domain IR 是唯一业务真相，SVG、PixiJS、X6、DOM 和编辑 overlay 只能从 IR 派生。
- **无损保留**: 已知字段进入 typed AST/IR；未知字段和未来 KiCad 节点必须保留 CST 并随回写保留，不能静默丢弃。
- **数值精度**: 坐标和尺寸使用 mm，导出时遵循 KiCad 常用的四位小数规整，避免拖拽浮点噪声污染文件。
- **连接语义**: 原理图编辑不能只保证视觉连线，必须通过 NetGraph 验证 pin endpoint、wire、junction、label 和 sheet pin 的 KiCad 连接语义。
- **验证闭环**: 重要阶段必须通过 TypeScript round-trip、KiCad CLI 打开/导出 SVG、kicad-happy schematic analyzer 或等价检查验证。
- **安全边界**: 外部 KiCad 文件、嵌入文本、URL、SVG 输出、大文件和未知节点都必须经过大小限制、转义和导出 guardrail。

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| KiCad S-expression CST 作为所有 KiCad 文档的最低保真层 | `.kicad_sym` 和 `.kicad_sch` 都是 S-expression，CST 是未知字段无损保留的基础 | ✓ Good |
| Symbol IR 与 Schematic IR 分离，但共享 KiCad Document Core | 符号定义和原理图实例语义不同，强行合并会混淆 source of truth | ✓ Good |
| `.kicad_sch` 中的 `lib_symbols` 复用现有 symbol parser/renderer | 避免重复实现符号图元，确保 symbol 与 schematic 使用同一渲染基准 | ✓ Good |
| 原理图编辑必须引入 NetGraph，不允许只做视觉拖拽 | KiCad 原理图的核心是连接语义，视觉正确但 net 错误不可接受 | — Pending |
| KiCad CLI 是黄金渲染源，kicad-happy 是语义分析辅助 | CLI 验证 KiCad 可读可渲染，kicad-happy 辅助检查 components/nets/pins | — Pending |
| Web-only 构造默认禁止导出到 KiCad 文件 | KiCad 文件表达不了的内容不能静默丢失或伪装成合法电路 | — Pending |

## Evolution

This document evolves at phase transitions and milestone boundaries.

**After each phase transition** (via `$gsd-transition`):
1. Requirements invalidated? → Move to Out of Scope with reason
2. Requirements validated? → Move to Validated with phase reference
3. New requirements emerged? → Add to Active
4. Decisions to log? → Add to Key Decisions
5. "What This Is" still accurate? → Update if drifted

**After each milestone** (via `$gsd-complete-milestone`):
1. Full review of all sections
2. Core Value check — still the right priority?
3. Audit Out of Scope — reasons still valid?
4. Update Context with current state

---
*Last updated: 2026-05-06 after completing Phase 9 Schematic Parser And Lossless Round Trip*
