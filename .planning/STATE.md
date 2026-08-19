---
gsd_state_version: 1.0
milestone: v3.0
milestone_name: milestone
status: verifying
stopped_at: Quick task 260812-ina cross-built Windows x86_64 preview delivered; six native target gates pending
last_updated: "2026-08-19T01:50:45Z"
last_activity: 2026-08-19 -- Completed quick task 260819-dfw: simplified the Java Windows EXE integration guide
progress:
  total_phases: 10
  completed_phases: 8
  total_plans: 22
  completed_plans: 22
  percent: 96
---

# Project State

## Project Reference

See: .planning/PROJECT.md (updated 2026-08-12)

**Core value:** PC 团队可按目标系统和架构使用自包含 C++ CLI 稳定导入、校验、转换并导出受支持 KiCad/GSch/DISA/IR 文件，客户自有 JAR 通过稳定进程合同调用。
**Current focus:** Windows x86_64 cross-build preview complete; six real-target release gates remain

## Current Position

Milestone: v3.0 C++ PC CLI Export Toolkit — ACTIVE
Phase: Quick task 260812-ina (Windows x86_64 EXE And Java Guide) — COMPLETE
Plan: 3 of 3 implementation tasks complete
Status: Windows x86_64 cross-build preview passed static/package checks; six formal target gates pending
Last activity: 2026-08-19 -- Completed quick task 260819-dfw: simplified the Java Windows EXE integration guide
UAT: CTest 65/65, PE/dependency/archive/checksum checks and Java 8 target compilation/real macOS CLI call passed; Windows/UOS/Kylin true-host gates not run

Progress: [██████████] 96%

## Milestone v3.0 Scope

Milestone v3.0 delivers native C++ CLI export/conversion archives for Windows x86_64/ARM64, UOS V20 desktop x86_64/ARM64 and Kylin V10 desktop x86_64/ARM64. TypeScript, Web, API, WASM, Node provider and our Java JAR implementations have been removed from the production tree; historical references remain only in GSD records and archived docs.

Target outcomes:

- `kicad-symbol-toolkit` CMake target and six fixed native release archives.
- CLI commands: `inspect`, `validate`, `import`, `export`, `convert`.
- Stable PC stdout JSON contract with `schemaVersion: "1.0"`, `ok`, `exitCode`, `formatId`, `kind`, `metrics`, `diagnostics`, `document`, `artifacts`, `outputFiles`.
- stderr human summary only; exit codes: `0` success, `1` parse/validation/export failure, `2` argument error, `3` IO/path/size-limit failure.
- C++ S-expression/JSON/XML parsers, Domain IR, exporters, artifact writer and semantic diff.
- Fixture matrix: `tlp250.kicad_sym`, `4xxx`, `74xGxx`, `video_schlib_VCC.*.dsym`, `MY-STM32/MY-STM32.kicad_sch`.
- PC release docs, six-platform format/path/failure-protection smoke, fixed `bin/contracts/docs` archive structure, dependency pin/audit, SHA-256 and per-platform rollback plan.
- Java 8+ standard-library ProcessBuilder reference for the customer's own JAR; no repository JAR/Maven deliverable.
- Phase 31 non-CLI removal remains in force; release readiness is evaluated separately on each of the six real target hosts.

## Milestone v2.2 Scope

Milestone v2.2 turned the current KiCad Web interop project into a reusable cross-platform toolkit and added the `gsch_symbol_lib` KiCad-like symbol dialect used by the `4xxx` and `74xGxx` fixtures.

Target outcomes:

- Pure TypeScript core SDK boundary with no Vue、PixiJS、DOM download helper or Node file-system dependency.
- Symbol dialect registry and first-class `gsch_symbol_lib` import/export adapter.
- Web format registry integration for new dialect import/export without duplicating export logic.
- Cross-platform CLI/sidecar contract for PC software on Windows、macOS、Linux.
- Fixture, semantic diff, package entrypoint, CLI smoke and security regression matrix.
- Web text upload/paste import and copyable/downloadable text export for no-extension `4xxx` / `74xGxx` GSch symbol libraries.
- DISA semantic round-trip gate for `4xxx.kicad_sym`, scoped to supported `SymbolLibraryIR` semantics preserved through the project `KicadSymbolIr` DISA extension.

## Quick Tasks Completed

The following v1 quick tasks remain relevant as foundation context:

| Date | Quick Task | Summary |
|------|------------|---------|
| 2026-08-19 | `260819-dfw` | 将 Java 客户接入指南精简为 61 行 Windows EXE 调用速查，保留必填/默认参数、最小 ProcessBuilder、DSYM/DFOO 格式映射、三重成功判定与退出码；规范源和当前交付包内文档字节一致。 |
| 2026-08-12 | `260812-ina` | 生成带 `cross-build` 标识的 Windows x86_64 EXE/ZIP，补齐 Java 8 编译、ProcessBuilder、协议校验、超时、原子发布及常见错误指南；PE/依赖/归档/校验和、CTest 65/65、Java 8 字节码和真实 macOS CLI 调用通过，Windows x64 真机门禁 pending。 |
| 2026-08-12 | `260812-dw9` | 将活动交付迁移为客户自有 Java 8+ JAR + Windows/UOS/麒麟双架构原生 CLI：`version` 增加 `os`/`arch`，六平台固定 `bin/contracts/docs` 归档、格式/UTF-8 路径/失败保护门禁与严格 JSON `ProcessBuilder` 参考已实现；macOS ARM64 clean Release、CTest 65/65、`version`/代表转换通过，六个真实目标平台全部 pending。 |
| 2026-07-06 | `260706-k0k-implement-dfoo-to-gftp-lossless-export-a` | 对齐 DFOO -> GFTP 无损导出：GFTP 根节点改写 `descr`，丝印线输出 `SILKTOP` 和 subclass 元数据，解析 `SILKTOP` 回归一到 `F.SilkS`，并通过 `KicadInteropLossless.*` property 嵌入 JSON/XML DFOO 原文；本地 CMake 构建、footprint/dfoo/gftp 定向 CTest 和完整 CTest 64/64 通过。 |
| 2026-07-01 | `260701-ojn-gftp-footprint-attributes-properties-gsy` | 补齐 GFTP footprint 输出覆盖：`.gftp` 继续保持只写 S-expression，同时写出已建模 `property` 节点和额外 `fp_text user`，覆盖 `Name` / `Device` 等字段；刷新 release matrix 报告里的 `.gsym` 文件名证据；本地 CMake 构建、footprint 定向测试、CTest 59/59 和 diff 空白检查通过。 |
| 2026-07-01 | `260701-n3m-gsym-gftp` | 修正 GSym/GFTP 导出合同：GSch artifact 默认后缀切换为 `.gsym`，新增只写 `gftp-footprint` 和 `.gftp` S-expression 导出，补格式注册、symbol/footprint 回归、CTest CLI contract 和 PC 指南；本地 CMake 构建与 CTest 59/59 通过。 |
| 2026-06-25 | `260625-x7h-disa-symbols-corpus-semantic-parity-audi` | 新增只读 DISA symbols corpus audit 脚本并纳入 release gate 文档；112 对外部 JSON/XML DSYM 完整 IR parity 通过，DSYM -> KiCad/GSch -> IR 可表达语义 mismatch 为 0，完整 IR 差异仅为目标格式不承载的 `pin.nameAt` / `pin.numberAt`，`BUSPCI-5V` / `video_schlib_BUSPCI-5V` 记录为已知源数据差异；本地脚本、构建、CTest 55/55 和 diff 空白检查通过。 |
| 2026-06-25 | `260625-wf4-release-hardening-reproducible-build-rep` | 补 Windows smoke 本地脚本和 PC stdout schema，明确干净 build/FetchContent 证据边界，清理 68 个被忽略旧 planning 索引项，更新 C++ CLI 架构说明，并抽出 DISA JSON/XML 共享 helper 与 lossless 测试 target；本地 CMake、构建和 CTest 55/55 通过；Windows smoke 仍需 Windows x64 主机执行。 |
| 2026-06-25 | `260625-vg6-6-25-disa-symbol` | 修复 6.25 DISA Symbol 导出问题：调整 DSYM Rectangle y 坐标投影，过滤默认 Arial/italic-no 字体字段，按截图口径设置合成 KiCad 属性字号，并补 SIM4X32 回归；本地 CMake、构建、DISA symbol 定向测试、CTest 54/54 和最小 stdin 样例通过。 |
| 2026-06-24 | `260624-ubm-disa-gsym` | 收口 DISA 到 GSym 再回读一致性：补 GSch 可表达语义投影、JSON/XML 单文件和目录输入回归，修复 `stroke width 0` 回读 `visible=false`，同步 PC 指南；本地 CMake、构建和 CTest 54/54 通过。 |
| 2026-06-24 | `260624-sdn-dsym` | 收口 DSYM 原样优先输出：保留源 Symbol metadata、避免合成字段反写 DSYM，补 SIM4X32 absent/explicit metadata 回归并同步 PC 指南；本地 CMake、构建和 CTest 54/54 通过。 |
| 2026-06-23 | `260623-txn-v3-0-pc` | 收敛 v3.0 发布门禁与 PC 公共合同漂移：补齐 Symbol Matrix 和 Phase 31 decommission 状态，撤回 DFOO/footprint 公共合同表述，修正 release/build 文档为 CMake/CTest + Windows 主机 smoke；REL-02 继续 pending。 |
| 2026-06-03 | `260603-kc7-c-cli-maintainability-refactor-extract-s` | 抽出 C++ S-expression AST helper、IR JSON writer 和测试公共 helper，简化 CMake 测试注册，在不改变 CLI/格式合同的前提下降低 parser、JSON writer 和测试 fallback 重复；本地 CMake、构建、CTest 50/50、代表性 clangd 和 diff 空白检查通过。 |
| 2026-06-03 | `260603-juh-c-include` | 为 C++ 子树新增 clangd Include Cleaner 严格配置、可选 `.clang-tidy`/CMake clang-tidy 入口和 warning-as-error 开关，文档化 clangd、clang-tidy、IWYU 使用方式，并通过本地 clangd、CMake、构建和 CTest 50/50。 |
| 2026-06-02 | `260603-04c-cpp-c` | 重写 `cpp/` 目录下 C++ 源码、头文件和相关测试的业务/维护注释，统一说明 CLI 安全边界、S-expression 保真、Domain IR、lossless 扩展、semantic diff 和 schematic 阶段能力，并通过本地 CMake/CTest 42/42。 |
| 2026-06-02 | `260602-wuq-c-cli-io` | 修复 C++ CLI 输出/输入格式合同、DISA 目录 IO guardrail、artifact 文件名校验、依赖审计和基础 CMake/clang-format 配置，并通过本地 CMake/CTest 42/42。 |
| 2026-06-02 | `260602-v5i-v3-0-c-c-cli-cmake-fixtures-pc-gsd` | 提前执行 v3.0 decommission，删除 TS/Web/API/Node/WASM/C ABI 生产路径，保留 C++ CLI、CMake、fixtures、PC docs 和 GSD history，并通过本地 CMake/CTest 37/37。 |
| 2026-06-02 | `260602-nv7-active-v3-0-pc-windows-x64-c-cli` | 将 active v3.0 重规划为 PC Windows x64 C++ 原生 CLI Export Toolkit，冻结 CLI 合同、fixture matrix、Phase 26-31 路线和 decommission 路径。 |
| 2026-06-02 | `260602-jvb-c-compile-commands-clangd-include` | 为 C++ 子树默认生成 `compile_commands.json`，新增仓库级 `.clangd` 并补齐直接 include，减少编辑器/clangd 误报爆红。 |
| 2026-05-22 | `260522-hd7-gsch-gsch-sym` | 将 GSch 文件后缀统一切换为 `.gsch_sym`，同步 SDK/API/Web/CLI、测试、文档和规划记录。 |
| 2026-05-22 | `260522-g75-disa-kicad` | 支持 DISA JSON/XML DSYM 目录批量转回 `.kicad_sym`，并用 `--compare-source` 在写出前阻断语义差异。 |
| 2026-04-29 | `260429-hox-kicad-sym` | 为浏览器工作台增加当前 KiCad 符号库的 `.kicad_sym` 下载导出入口。 |
| 2026-04-29 | `260429-k31-web-kicad-ir` | 支持 Web 端选择拖拽 KiCad 符号局部元素，将坐标回写到可导出的 `.kicad_sym`。 |
| 2026-04-29 | `260429-kqb-kicad-web-kicad-sym` | 支持 Web 端编辑符号文本、属性和 pin 关键参数。 |
| 2026-04-29 | `260429-l1g-kicad-web-kicad-sym` | 支持 Web 端编辑符号图元线宽并回写导出 `.kicad_sym`。 |
| 2026-04-29 | `260429-qgx-kicad-symbol-ir-json` | 支持从当前 Web 编辑态 `SymbolLibraryIR` 导出稳定 JSON 投影。 |
| 2026-05-07 | `260507-du3-kicad` | 增加 KiCad CLI 原理图 SVG 黄金基准，统一 NewStroke 字号缩放并支持 `~{...}` 上划线渲染。 |
| 2026-05-07 | `260507-ebh-kicad-pixi-pin-pin-kicad-newstroke` | 对齐 Pixi 原理图 pin 文本黄金标准，跳过 hidden pin 并保留 KiCad NewStroke 字号换算。 |
| 2026-05-07 | `260507-eo1-web-pin` | 修正 Web 原理图 NewStroke 可见笔画缩放和垂直 pin number 线外侧锚点，锁定 U5 密集 pin number 到 pin 线的间距并更新 `dist-web`。 |
| 2026-05-07 | `260507-d6e-docs-kicad-symbol-web-rendering-implemen` | 更新 Xpeedic 版 PPT，使其从旧版符号渲染专题升级为 v2.0 KiCad Web Interop 与原理图渲染/编辑演进叙事。 |
| 2026-05-08 | `260508-epr-disa-symbolpackage-json-dsym` | 增加 DISA SymbolPackage `.json.dsym` 导出，按 `SymbolIR` 生成对象池 JSON、Web payload/download 和 UI 导出入口。 |
| 2026-05-08 | `260508-gih-fast-xml-parser-xmlbuilder2-zod-disa-sym` | 用 `fast-xml-parser`、`xmlbuilder2`、`zod` 工程化 DISA XML 解析、写出和 canonical 对象池运行时校验。 |
| 2026-05-08 | `260508-h2t-code-simplification` | 抽取 SVG/download 共享工具，清理 unused 死代码，并配置 Vite manualChunks 降低 Web 主入口体积。 |
| 2026-05-08 | `260508-ki7-disa` | 合并符号库 DISA 导出入口，一次导出生成 XML 与 JSON，并让 PixiJS 原理图初始视口居中展示。 |
| 2026-05-08 | `260508-p1g-kicad-web` | 恢复 MY-STM32 原理图黄金基线，精简 bounds、PixiJS scene、工作台 helper 和导出 composable，并完成全量验证。 |
| 2026-05-08 | `260508-rpu-pixijs-cacheastexture` | 移除原理图 PixiJS 缩放内容层的 `cacheAsTexture` 路径，保留 render group 与 viewport-only transform，修复缩放失真。 |
| 2026-05-08 | `260508-tg8-web-kicad-svg-pixijs` | 修复 Web 原理图 KiCad SVG/PixiJS 还原差异：多单元 Reference 后缀、默认网格禁用、PixiJS pin 样式标记、A4 页面尺寸和当前 fixture 数量基线。 |
| 2026-05-09 | `260509-jq6-symbol-initial-zoom` | 调低符号 PixiJS 画布首次适配缩放上限，并把 GSch `effects hide` 属性合并为 IR 有效隐藏状态，避免隐藏元数据横穿画布。 |
| 2026-05-09 | `260509-k9x-pc-sidecar-smoke-gate` | 新增 PC sidecar 真实子进程 smoke gate，验证 `dist/cli.js` 参数数组调用、GSch 文件导出、stdout JSON artifact 和 1/2/3 错误码分层。 |
| 2026-05-09 | `260509-l52-sourcemap` | 移除生产 sourcemap，限制 PC npm 包文件与生产依赖，默认 SVG 首屏并按需加载 Pixi、DISA 重依赖和完整 NewStroke 字形。 |
| 2026-05-09 | `260509-m7f-sdk-cli-web-npm-run-build-src-web` | 拆分 SDK/CLI package build 与 Web build，默认 `npm run build` 不再编译不发布的 `src/web`，并增加 Terser package JS 压缩/丑化和 npm pack dry-run 边界校验。 |
| 2026-05-09 | `260509-mzf-pc-cli-sidecar` | 重构 PC 端集成合同为 CLI sidecar 优先指南，明确 PC 安装包随带 Node runtime、`dist` 产物和生产依赖，通过参数数组调用 `node dist/cli.js` 并解析 stdout JSON。 |
| 2026-05-09 | `260509-o88-pc-gsch` | 精简 PC 端 GSch 导出工具调用指南，明确 `inspect -> validate -> convert -f gsch-symbol-lib`、`.gsch_sym` 输出和参数数组调用要求。 |
| 2026-05-09 | `260509-oei-pc` | 补充 PC 端生产环境集成说明，明确导出按钮可调用随包 CLI sidecar 导出 `.gsch_sym` 或无后缀 GSch 文本文件。 |
| 2026-05-11 | `260511-cmc-docs-pc-md` | 重写 PC 端集成使用指南，按团队 SOP 固化职责边界、sidecar 调用契约、stdout JSON 判断、验收门禁、故障排查和版本变更管理。 |
| 2026-05-11 | `260511-eaq-implement-windows-x64-single-exe-packagi` | 增加 Windows x64 单 exe 打包链路，复用 CLI runner，通过 Node SEA、esbuild 和 postject 生成 `dist-exe/kicad-symbol-toolkit-win-x64.exe`。 |
| 2026-05-11 | `260511-eyo-rewrite-pc-usage-guide-for-windows-singl` | 将 PC 端使用指南改写为 Windows x64 单 exe 使用指南，明确 `exePath` 调用、PowerShell 示例、stdout JSON 判断和验收清单。 |
| 2026-05-11 | `260511-j06-replace-generic-handwritten-infrastructu` | 用 `sexpr-plus`、`commander` 和 `piscina` 替换通用解析、CLI 参数和 API worker pool 基础设施，保留 KiCad 领域 IR/渲染/互转语义与现有安全上限。 |
| 2026-05-11 | `260511-jft-minify-and-compress-dist-api-build-outpu` | 将 `dist-api` 纳入 Terser 丑化压缩流程，`build:api` 现在清理、编译并压缩 API 产物，同时保持 package 压缩脚本兼容。 |
| 2026-05-11 | `260511-jnw-build-and-verify-windows-x64-pc-exe-pack` | 生成 `dist-exe/kicad-symbol-toolkit-win-x64.exe` 和 `.zip` 交付产物，并完成 macOS 可执行的构建、CLI、测试和类型检查验证；Windows exe smoke 需在 Windows x64 机器补跑。 |
| 2026-05-11 | `260511-k9y-web-symbol-ir-ux` | 修复 Web 首屏空 Symbol IR 进入符号 renderer 的异常路径，增加符号/原理图样例加载失败空态、重试入口和无数据导出禁用。 |
| 2026-05-11 | `260511-lhf-tlp250-my-stm32-loading` | 为 TLP250 符号样例和 MY-STM32 原理图样例的初始加载状态增加可见 loading 指示，并保留减弱动画支持。 |
| 2026-05-11 | `260511-qwj-svg` | 恢复符号库和原理图工作台的默认视图首项策略，避免首次进入或切换工作台时错误默认选中 SVG。 |
| 2026-05-12 | `260512-f4a-dev-api` | 为 `dev:api` 增加项目内安全构建缓存清理，清除白名单构建产物、工具缓存和 `*.tsbuildinfo` 后再执行 API 构建启动链路。 |
| 2026-05-12 | `260512-foy-windows-pnpm-dev-api` | 统一内部依赖到 pnpm workspace 链接，根脚本和子包构建脚本改用 pnpm，生成 `pnpm-lock.yaml` 并验证 `dev:api` 清理后可构建启动。 |
| 2026-05-21 | `260521-l89-windows-cli-output-eisdir` | 修复 CLI 单 artifact 输出到已存在目录时的 `EISDIR`，自动写入目录内 artifact 文件名，并补充 sidecar/exe smoke 覆盖。 |
| 2026-05-21 | `260521-wzh-api-multipart-worker` | 修复 API 未知导出格式运行时误成功、multipart 文本字段默认截断、自建 worker pool 关闭泄漏、`xmlbuilder2` 生产依赖漏洞和回归文件准入。 |

## Accumulated Context

### Decisions

Decisions are logged in PROJECT.md Key Decisions table.
Recent decisions affecting current work:

- Use KiCad S-expression CST as the lossless base layer for all KiCad documents.
- Keep Symbol IR and Schematic IR separate, but share the KiCad Document Core.
- Reuse existing `.kicad_sym` parser and renderer for `.kicad_sch` embedded `lib_symbols`.
- Introduce NetGraph before treating schematic edits as export-safe.
- Use KiCad CLI as golden KiCad compatibility oracle and kicad-happy as semantic analysis aid.
- Use a dialect adapter for `gsch_symbol_lib` instead of forking the KiCad symbol parser.
- v3.0 production deliverables are six native C++ CLI archives for Windows/UOS/Kylin on x86_64/ARM64.
- Keep the internal C++ core library for reuse, but do not expose public SDK, C ABI, WASM, Node provider or API server in active v3.0 scope.
- The customer owns the Java 8+ JAR and calls the matching CLI through ProcessBuilder; Phase 33 repository JAR delivery is superseded.
- TypeScript/Web/API/Node/WASM production paths were removed early by direct user request on 2026-06-02; GSD history remains for traceability.

### Roadmap Evolution

- 2026-08-12: Quick task `260812-dw9` superseded the Phase 33 Java JAR delivery with customer-owned Java integration and six native Windows/UOS/Kylin targets.
- 2026-08-11: Phase 33 added for the customer-required Java 17 shaded JAR process adapter and Windows SDK delivery.

- 2026-05-06: Milestone v2.0 added for KiCad schematic Web interoperability.
- 2026-05-06: Phase numbering continues from the prior roadmap; v2.0 starts at Phase 8.
- 2026-05-06: Phase 8 planned with context, research and three executable plans.
- 2026-05-06: Phase 8 completed and verified, establishing shared KiCad document core primitives, CST helpers and root contract.
- 2026-05-06: Phase 9 planned with context, research, validation strategy, pattern map and four executable plans.
- 2026-05-06: Phase 9 completed and verified, establishing `.kicad_sch` typed AST, Schematic IR and source-preserving serializer.
- 2026-05-06: Phase 10 planned with context, UI contract, research, validation strategy, pattern map and four executable plans.
- 2026-05-06: Phase 10 completed and verified, delivering SVG/PixiJS schematic rendering from `SchematicIR`.
- 2026-05-08: Phase 11 planned and completed, delivering IR-backed schematic editing commands, Web inspector integration and `.kicad_sch` materialization for supported edits.
- 2026-05-08: Phase 11.1 inserted after Phase 11: DISA Symbol Library Import Export Interop (URGENT).
- 2026-05-08: Phase 11.1 planned with context, research, four executable plans and validation checklist.
- 2026-05-08: Phase 11.1 completed, delivering DISA SymbolPackage XML/JSON import, canonical validation, Symbol IR conversion, Web import UI and XML/JSON DSYM export.
- 2026-05-08: Phase 12 planned and completed, delivering SchematicIR-derived NetGraph, label/no-connect/sheet pin diagnostics, stable snapshots and edit-after semantic diff fixtures.
- 2026-05-08: Phase 13 planned and completed, delivering TypeScript round-trip validation reports, KiCad CLI SVG export validation, equivalent component/net analysis and CI-ready schematic validation JSON.
- 2026-05-08: Phase 14 planned and completed, delivering schematic input limits, SVG/URL sanitization, large schematic PixiJS layer separation and Chinese support/architecture docs.
- 2026-05-08: Milestone v2.0 audit passed with 35/35 requirements satisfied, 8/8 phases verified and no critical integration gaps.
- 2026-05-08: Milestone v2.1 started for Web Performance Optimization after OMX performance review identified bundle weight, PixiJS full redraw churn, duplicate NewStroke layout and bounds allocation hotspots.
- 2026-05-08: Phase 15 plan 15-01 completed first-wave render hot-path optimizations: SVG NewStroke layout metrics reuse, single-pass bounds calculations, and removal of currently invisible hover-triggered schematic full redraw.
- 2026-05-08: Phase 15 plan 15-02 completed PixiJS scene lifecycle split: pan/zoom now update root transforms, stable content/connectivity layers use explicit cacheAsTexture, and controls layers remain interactive.
- 2026-05-08: Phase 15 plan 15-03 completed Web bundle and performance budget harness: lazy PixiJS/SVG/export loading, narrowed Ant Design Vue registration, and reproducible bundle/runtime baseline output.
- 2026-05-08: Phase 15 completed all three plans and satisfies PERF-01 through PERF-05 for the current v2.1 Web Performance Optimization scope.
- 2026-05-09: Milestone v2.2 drafted for Universal Symbol Dialect Toolkit after new `4xxx` and `74xGxx` fixtures introduced a `gsch_symbol_lib` KiCad-like symbol text dialect requirement.
- 2026-05-09: v2.2 roadmap defines phases 16-20: core SDK boundary, symbol dialect registry and GSch adapter, Web format registry integration, CLI/PC integration contract, and release/regression matrix.
- 2026-05-09: Phase 16 planned and completed, delivering package exports, CJS package build, public SDK facade, core schematic JSON projection and package boundary regression tests.
- 2026-05-09: Phase 17 planned and completed, delivering symbol dialect registry, `gsch_symbol_lib` parser/export adapter, SDK format integration, semantic diff helpers and GSch fixture regression tests.
- 2026-05-09: Phase 18 planned and completed, delivering Web symbol format registry, `gsch_symbol_lib` export target, KiCad/GSch automatic symbol import and DISA import compatibility.
- 2026-05-09: Phase 19 planned and completed, delivering Node CLI/sidecar contract, five CLI subcommands, JSON stdout/stderr semantics, package bin and PC integration documentation.
- 2026-05-09: Phase 20 planned and completed, delivering release regression matrix, v2.2 release notes, aggregate regression tests, `release:matrix` script and final validation gate.
- 2026-05-09: Phase 21 added for `4xxx` and `74xGxx` no-extension GSch text upload import, pasted text import and text export support.
- 2026-05-09: Phase 21 completed and verified, delivering Web no-extension upload/paste import, GSch text preview/copy/download, source filename inheritance, and PC/CLI text file import/export regressions.
- 2026-05-11: Phase 22 added and started for Node backend parser API, worker pool, provider evaluation layer and Web projection-only guardrails.
- 2026-05-11: Phase 22 completed, delivering Fastify API import/export/validate routes, worker_threads pool, parser provider catalog, Web API client/fallback and production Web entry parser import guard.
- 2026-05-21: Phase 23 added for `4xxx.kicad_sym` KiCad native -> DISA XML/JSON -> KiCad native or `gsch_symbol_lib` strict round-trip parity and diff diagnostics.
- 2026-05-21: Phase 23 completed and verified, delivering DISA JSON/XML semantic round-trip report, `KicadSymbolIr` extension preservation, CLI/sidecar coverage and release matrix gate.
- 2026-05-21: Milestone v2.2 audit passed with 25/25 requirements satisfied, 8/8 phases verified, and historical release matrix evidence passing.
- 2026-05-21: Milestone v2.2 archived to `.planning/milestones/v2.2-ROADMAP.md`, `.planning/milestones/v2.2-REQUIREMENTS.md` and `.planning/milestones/v2.2-MILESTONE-AUDIT.md`.
- 2026-06-02: Phase 24 completed, establishing the C++20/CMake baseline, DTO envelope, placeholder provider boundaries and historical TypeScript oracle comparison entry.
- 2026-06-02: Phase 25 completed, re-scoping active v3.0 from cross-end C++ provider migration to PC Windows x64 C++ native CLI Export Toolkit.
- 2026-06-02: v3.0 roadmap now defines phases 26-31: native CLI shell and Windows packaging, S-expression CST/source preservation, symbol export matrix, schematic export matrix, PC release gate/docs and TypeScript/Web/API decommission.
- 2026-06-02: Phase 27 completed, delivering C++ S-expression tokenizer, CST parser, root-token format detection, source spans, printer and resource-limit tests.
- 2026-06-02: Phase 28 completed, delivering C++ Symbol AST/IR, KiCad/GSch/DISA symbol export matrix, DISA DSYM directory rebuild, `--compare-source` semantic diff guard and C++/TypeScript symbol oracle parity.

### Pending Todos

- Collect separate pass evidence on Windows x86_64, Windows ARM64, UOS V20 x86_64, UOS V20 ARM64, Kylin V10 x86_64 and Kylin V10 ARM64 real hosts.
- Keep the DFOO/GFTP PC contract covered by local CTest and each applicable target smoke; KiCad `.kicad_mod` remains internal/future scope.
- Optional: connect true Python kicad-happy analyzer later if the environment standardizes on Python 3.10+; Phase 13 currently ships the accepted TypeScript equivalent analyzer.

### Blockers/Concerns

- Do not expand active v3.0 back into Web/API/WASM/Node provider or public SDK work without an explicit new milestone decision.
- All six formal targets are pending; macOS ARM64 development evidence cannot be used to claim any Windows/UOS/Kylin release readiness.
- DFOO/GFTP is part of the v3.0 PC footprint contract for `.json.dfoo` / `.xml.dfoo` -> `gftp-footprint`; KiCad `.kicad_mod` and footprint IR JSON remain internal capabilities.
- KiCad visual fidelity and KiCad net semantics remain separate gates; both must pass before claiming schematic export parity.
- `4xxx` and `74xGxx` are local GSch fixtures and have no extension; CLI auto-detection must not rely solely on `.gsym` file suffix filtering.

## Deferred Items

| Category | Item | Status | Deferred At |
|----------|------|--------|-------------|
| PCB | `.kicad_pcb` board import/render/edit | Future milestone | v2.0 scoping |
| Footprint | Public KiCad `.kicad_mod` footprint geometry import/export/render/edit | Future milestone; DFOO/GFTP PC conversion is supported separately | v2.0 scoping; DFOO/GFTP promoted 2026-07-03 |
| Collaboration | Multi-user schematic editing with CRDT/OT | Future milestone | v2.0 scoping |
| Simulation | Full SPICE/ERC replacement | Future milestone | v2.0 scoping |
| Native Embedding | C/C++ dynamic library or WASM component | Future milestone | v3.0 re-scope |
| Web/API/WASM Provider | Web UI, API server, WASM provider, Node provider production paths | Deferred outside active v3.0 | v3.0 re-scope |
| Dialects | Additional KiCad-like symbol dialects beyond `gsch_symbol_lib` | Future milestone | v2.2 scoping |
| quick_task | `260508-qqb-toolbar-button-states` | missing | v2.2 milestone close |
| quick_task | `260509-l52-sourcemap` | missing | v2.2 milestone close |
| quick_task | `260509-m7f-sdk-cli-web-npm-run-build-src-web` | missing | v2.2 milestone close |
| quick_task | `260511-hyr-node` | unknown | v2.2 milestone close |
| quick_task | `260511-lhf-tlp250-my-stm32-loading` | missing | v2.2 milestone close |
| quick_task | `260511-ohw-code-review-line-cap-remediation` | missing | v2.2 milestone close |
| quick_task | `260511-rer-eslint-unused-cleanup-and-lint-baseline` | missing | v2.2 milestone close |
| quick_task | `260521-jhq-package-json-windows-exe-disa` | incomplete | v2.2 milestone close |
| quick_task | `260521-k0g-windows-exe-build-plan` | incomplete | v2.2 milestone close |
| quick_task | `260521-w43-disa` | missing | v2.2 milestone close |

## Session Continuity

Last session: 2026-08-12T05:59:48Z
Stopped at: Quick task 260812-ina cross-built Windows x86_64 preview delivered; six native target gates pending
Resume file: .planning/quick/260812-ina-windows-x86-64-exe-java-8/260812-ina-SUMMARY.md
