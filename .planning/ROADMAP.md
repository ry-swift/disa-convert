# Roadmap: KiCad Web Interop Renderer

## Overview

项目已经从 `.kicad_sym` 符号互通演进到 KiCad Web 互通核心：以 TypeScript KiCad S-expression CST、Typed AST 和 Domain IR 为唯一业务真相，SVG、PixiJS、Web UI、CLI 和 PC 端调用适配层都只作为同一份 IR 的投影。

完整历史路线已按里程碑归档，当前文件保留最新 active milestone、已完成 milestone 索引和后续候选方向，避免 ROADMAP 在后续迭代中持续膨胀。

## Milestone v2.2 Universal Symbol Dialect Toolkit

**Status:** active; planning complete.
**Scope:** 将当前 Web 端 `.kicad_sym`、`.kicad_sch`、SVG、DISA、JSON 导出能力抽成跨端工具包，并新增 `4xxx` / `74xGxx` 使用的 `gsch_symbol_lib` KiCad-like 符号文本格式。

### Phase 16: Core SDK And Package Boundary

**Goal:** 把 S-expression、KiCad AST/IR、DISA、JSON 和 serializer 的纯核心能力整理成 Web/Worker/Node/PC 都能调用的稳定 public API。
**Requirements:** SDK-01, SDK-02, SDK-03
**Depends on:** Phase 15
**Plans:** 3/3 complete.

Success criteria:

1. Core package entrypoints do not import Vue、PixiJS、DOM download helpers or Node file-system APIs.
2. Public API covers parse、inspect、convert、export、diagnostics and metrics.
3. Package exports declare ESM、CJS、types and universal/default entrypoints with tests.
4. Existing Web app still builds through thin adapters.

Completed 2026-05-09:

- `16-01` Package Boundary And Entry Points.
- `16-02` Public SDK Facade And Core JSON Export.
- `16-03` SDK Boundary Regression Guards.

### Phase 17: Symbol Dialect Registry And GSch Adapter

**Goal:** 建立符号库方言 registry，并把 `gsch_symbol_lib` 作为第一种 KiCad-like text dialect 接入同一 Symbol IR。
**Requirements:** DIALECT-01, DIALECT-02, DIALECT-03, DIALECT-04, DIALECT-05
**Depends on:** Phase 16
**Plans:** 3/3 complete.

Success criteria:

1. `parseDocumentRoot` 或等价入口可识别 `kicad_symbol_lib`、`kicad_sch`、`gsch_symbol_lib`。
2. `4xxx` 和 `74xGxx` 可解析到 SymbolLibraryIR，并保留未知 CST entry。
3. SymbolLibraryIR 可导出回 `gsch_symbol_lib`，root/generator/关键字符合目标 PC 软件要求。
4. KiCad native 和 GSch dialect semantic diff 覆盖 symbol、property、pin 和 graphic。

Completed 2026-05-09:

- `17-01` Symbol Dialect Registry And Root Detection.
- `17-02` GSch Adapter And SDK Integration.
- `17-03` Validation And GSD State Update.

### Phase 18: Web Format Registry Integration

**Goal:** 让 Web 工作台通过 format registry 暴露新导入/导出格式，移除导出目标散落常量带来的扩展风险。
**Requirements:** WEB-01, WEB-02, WEB-03
**Depends on:** Phase 17
**Plans:** pending

Success criteria:

1. 符号导出目标新增 `gsch_symbol_lib`，下载 payload、文件名、content type 由 registry 提供。
2. Web 导入能自动识别 KiCad native 和 GSch dialect，并进入同一编辑/渲染链路。
3. Web UI 不复制 KiCad/DISA/export serializer 逻辑。
4. `.kicad_sym`、DISA、JSON、SVG 既有导出行为保持不变。

### Phase 19: CLI And PC Integration Contract

**Goal:** 提供 PC 软件可调用的跨平台 CLI/sidecar/API contract，让 Windows、macOS、Linux 宿主都能执行转换、检查和导出。
**Requirements:** CLI-01, CLI-02, CLI-03, CLI-04
**Depends on:** Phase 16, Phase 17
**Plans:** pending

Success criteria:

1. CLI 支持 `import`、`export`、`convert`、`inspect`、`validate` 子命令。
2. CLI 支持 stdin/stdout 和文件路径输入输出，错误走 stderr，机器结果走 JSON。
3. CLI 文档覆盖 Node/Electron、Tauri sidecar、Qt/C++ process call 三类集成方式。
4. 跨平台路径、UTF-8、换行、退出码和大文件限制有测试或明确验证。

### Phase 20: Release Matrix And Regression Gates

**Goal:** 建立可发布工具包的回归矩阵，确保新增方言和跨端调用不破坏已有 KiCad/Web/DISA 能力。
**Requirements:** QA-01, QA-02, QA-03, SEC-01, SEC-02
**Depends on:** Phase 18, Phase 19
**Plans:** pending

Success criteria:

1. Fixtures 覆盖 `4xxx`、`74xGxx`、`tlp250.kicad_sym`、DISA XML/JSON 和原理图样例。
2. `npm run build`、`npm test`、Web build、CLI smoke test 和 package entrypoint test 全部通过。
3. 安全限制覆盖 Web、Worker、CLI 和 PC sidecar 入口。
4. 发布说明明确 public API、支持格式、非支持字段和集成示例。

## Milestone v2.1 Web Performance Optimization

**Status:** completed 2026-05-08; ready for formal archival.
**Scope:** 将 OMX 性能审查结果转化为可验证的 GSD 优化任务，优先处理 Web 启动体积、PixiJS 交互重绘、NewStroke 文本布局重复计算、几何 bounds 分配和性能预算基线。

### Phase 15: Performance Optimization Baseline

Completed. Established performance budgets, first-wave render hot-path optimizations, PixiJS scene lifecycle split and Web bundle baseline.

## Milestone v2.0 KiCad Schematic Web Interop

**Status:** shipped 2026-05-08.
**Archive:** `.planning/milestones/v2.0-ROADMAP.md`、`.planning/milestones/v2.0-REQUIREMENTS.md`、`.planning/milestones/v2.0-MILESTONE-AUDIT.md`.

### Phase 8: KiCad Document Core Unification

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 9: Schematic Parser And Lossless Round Trip

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 10: Schematic Rendering Pipeline

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 11: Schematic Editing Commands

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 11.1: DISA Symbol Library Import Export Interop

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 12: NetGraph Connectivity Semantics

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 13: KiCad Round Trip Validation Harness

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

### Phase 14: Scale Security And Product Handoff

Completed. Full details are archived in `.planning/milestones/v2.0-ROADMAP.md`.

## Other Completed Milestones

- [x] **v1.0 Baseline** - 建立 `.kicad_sym` 导入、AST/IR、SVG/PixiJS 渲染、基础编辑和 `.kicad_sym` 导出闭环。

## Current Status

**Latest completed milestone:** v2.1 Web Performance Optimization, completed 2026-05-08.
**Active milestone:** v2.2 Universal Symbol Dialect Toolkit; Phase 17 complete and Phase 18 ready for detailed discussion/planning.

**Milestone evidence:**

- v2.0 phases complete: 8/8.
- v2.0 plans complete: 28/28.
- v2.0 requirements satisfied: 35/35.
- Milestone audit: PASS.
- v2.1 Phase 15 plans complete: 3/3.
- v2.2 Phase 16 plans complete: 3/3.
- v2.2 Phase 17 plans complete: 3/3.
- Last validation run recorded in v2.1 state: `npm run typecheck`, `npm test`, `npm run build:web`, `npm run perf:baseline`, and `npm run validate:schematic -- --no-require-kicad-cli --report .planning/validation/schematic-roundtrip-report.json` all passed.
- Last validation run recorded in v2.2 Phase 16: `npm run typecheck`, `npm test`, `npm run build`, `npm run build:package:cjs`, `npm run build:web`, and CJS `require('./dist-cjs/index.js')` smoke test all passed.
- Last validation run recorded in v2.2 Phase 17: `npm run typecheck`, `npm test`, `npm run build`, `npm run build:package:cjs`, and `npm run build:web` all passed.

## Next Phase

Start Phase 18 with `$gsd-discuss-phase 18` or `$gsd-plan-phase 18`. The first implementation target is Web format registry integration so the workbench can expose `gsch_symbol_lib` import/export through the shared SDK artifact path.

## Future Candidates

These items are intentionally outside v2.2 and should be re-evaluated during future milestone definition:

- `.kicad_pcb` board import, render and edit.
- `.kicad_mod` footprint geometry import, render and edit.
- Multi-user schematic editing with CRDT/OT or another real-time collaboration model.
- Full SPICE simulation and ERC replacement.
- Backend upload queue, tenant rate limiting and API-level abuse controls.
- Multi-sheet high-volume schematic benchmark fixtures.
- True Python kicad-happy analyzer integration once the runtime standardizes on Python 3.10+.
- Native C/C++ dynamic library or WASM component embedding after the CLI/sidecar path is validated.
- Additional KiCad-like symbol dialects after the `gsch_symbol_lib` registry contract proves stable.
