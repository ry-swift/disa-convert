<!-- GSD:project-start source:PROJECT.md -->
## Project

**KiCad Symbol PC CLI Export Toolkit**

这是一个面向 PC 团队交付的 KiCad/GSch/DISA 文件导出与转换工具项目。v3.0 的格式引擎已收敛为 Windows x64 C++ 原生 CLI；Java 17 客户端 JAR 只作为稳定 stdout JSON 合同的进程适配层。PC 团队可随产品携带独立 EXE 与 JAR，稳定导入、校验、转换并导出受支持的 KiCad、GSch、DISA 和内部 IR 文件。

系统继续以 KiCad S-expression CST、Typed AST 和 Domain IR 作为语义真相；SVG、PixiJS、DOM、X6、Web UI、Node API、WASM 和 TypeScript 实现都已经退出 v3.0 生产树。历史实现只保留在 GSD 记录、里程碑归档和 Git 历史中，不作为 build/release 路径。

**Core Value:** PC 团队可直接调用自包含 C++ CLI，Java 客户也可通过单一 shaded JAR 调用该 CLI；受支持语义不会在目标格式之间静默丢失。

### Constraints

- **CLI first**: active scope 只面向进程级 C++ CLI；Web/API/WASM/Node provider 只能作为历史实现，不作为生产或回滚入口。
- **Java adapter**: `java/` 只封装 CLI 进程合同、超时和输出发布，不复制格式逻辑，不承诺进程内 SDK/ABI。
- **格式兼容**: `.kicad_sym` 和 `.kicad_sch` 必须按 KiCad S-expression 语义解析和生成，不能用正则或画布状态拼接文件。
- **数据真相**: KiCad Domain IR 是业务真相；CLI JSON、文本 artifact 和 diagnostics 都从 IR 或 source-preserving AST 派生。
- **无损保留**: 已知字段进入 typed AST/IR；未知字段和未来 KiCad 节点必须保留 CST 并随回写保留，不能静默丢弃。
- **安全边界**: 外部输入、嵌入文本、URL、SVG 输出、大文件、未知节点和 DSYM 目录都必须经过大小限制、深度/token 限制、转义、路径归一化和导出 guardrail。
- **已退役路径**: `apps/web`、`apps/api`、`apps/cli`、TypeScript packages、Vite/Vue/Pixi/API scripts、Node single-exe packaging、WASM/C ABI targets 已从生产树移除；保留 fixtures、PC docs、C++ source/tests、GSD history 和 CMake tooling。
<!-- GSD:project-end -->

<!-- GSD:stack-start source:research/STACK.md -->
## Technology Stack

## Recommended Stack
| Area | Recommendation | Rationale | Confidence |
|------|----------------|-----------|------------|
| Language | C++20 | v3.0 生产目标是 Windows x64 原生 CLI，需要可静态/自包含打包、明确资源控制和稳定 native toolchain | High |
| CLI | CLI11 | 命令、选项、help/version 和参数错误分层清晰；生产启用前必须 pin/audit | Medium |
| JSON | nlohmann/json | stdout PC 合同、IR JSON 和 DISA JSON 需要稳定读写；生产启用前必须 pin/audit | Medium |
| XML | pugixml | DISA XML DSYM 需要轻量、成熟的 C++ XML 解析/写出能力；生产启用前必须 pin/audit | Medium |
| Parser | 自研 S-expression CST/AST parser | `.kicad_sym`、`.kicad_sch` 和 `gsch_symbol_lib` 需要 token、span、sourceText、未知节点保留和资源限制 | High |
| Domain Model | KiCad Domain IR | 作为 KiCad/GSch/DISA/IR 互转和 diagnostics 的统一 source of truth | High |
| Test Runner | CTest + GoogleTest | C++ parser/exporter/CLI contract 需要 host-side 单元测试和可集成到 CMake 的回归测试 | High |
| Java Client | JDK 17 + Maven | 客户 JAR 只封装 CLI 进程合同、超时与安全输出发布 | High |
| Java JSON | Jackson 3.0.0（shaded） | 解析 stdout JSON；重定位后不泄漏到客户依赖或公共 API | High |
| Golden Oracle | KiCad CLI 10.0.1 | 验证受支持 KiCad native artifacts 可读、可导出 | High |
## What Not To Use
- 不把 TypeScript SDK、Vue/Vite/Pixi、Fastify API、Node single-exe packaging 作为 v3.0 最终生产路径。
- 不把 PixiJS DisplayObject、SVG、DOM、X6 或画布状态作为业务真相。
- 不用正则解析 KiCad/GSch S-expression，因为嵌套、字符串转义、未知字段和版本差异都会导致错误。
- 不在 v3.0 暴露进程内格式 SDK、C ABI dynamic library、WASM provider、Node provider 或 PC in-process library；Java JAR 只属于进程适配层。
## Version Notes
- 当前本机 KiCad CLI: `10.0.1`。
- v3.0 发布产物：`kicad-symbol-toolkit-win-x64.exe`。
- Java 交付产物：`kicad-toolkit-client-1.0.0.jar`，Maven 坐标 `com.xpeedic.kicad.toolkit:kicad-toolkit-client:1.0.0`。
- v3.0 开发 CMake target：`kicad-symbol-toolkit`。
- C++ 生产依赖仅允许评估 `CLI11`、`nlohmann/json`、`pugixml`；测试依赖使用 GoogleTest/CTest。
## References
- KiCad Symbol Library File Format: https://dev-docs.kicad.org/en/file-formats/sexpr-symbol-lib/index.html
- KiCad S-expression Format: https://dev-docs.kicad.org/en/file-formats/sexpr-intro/
- KiCad CLI: https://docs.kicad.org/master/en/cli/cli.html
<!-- GSD:stack-end -->

<!-- GSD:conventions-start source:CONVENTIONS.md -->
## Conventions

- 格式处理入口保持进程级 C++ CLI；Java JAR 只适配该进程合同；`cpp/include/kicad_interop/` 是内部公共头，不承诺稳定 SDK/ABI。
- CLI stdout JSON 是 PC 合同面；内部 C++ DTO 可用 snake_case，但序列化字段必须保持既有 camelCase。
- 新增格式能力必须先进入格式注册表和领域 adapter，再接入 command pipeline，避免在 CLI 参数层硬编码格式细节。
- DFOO/GFTP 已进入 v3.0 PC footprint 合同：`.json.dfoo` / `.xml.dfoo` 使用 `gftp-footprint` 导出 `.gftp`；`kicad-footprint` 和 `footprint-ir-json` 仍是内部能力。
<!-- GSD:conventions-end -->

<!-- GSD:architecture-start source:ARCHITECTURE.md -->
## Architecture

当前生产架构是 Java 进程适配层 + C++ CLI + internal core library：

```text
Java API (optional) -> ProcessBuilder / stdout contract
  -> CLI args / input loader
  -> format registry
  -> S-expression / JSON / XML parser
  -> CST / typed AST / Domain IR
  -> command pipeline
  -> domain adapter export / diagnostics
  -> stdout JSON + optional artifact files
```

Java 层只负责进程、合同、超时和暂存输出原子发布；`formats` 负责格式能力，`command_pipeline` 负责统一命令路由，symbol/schematic/footprint adapter 负责领域语义。KiCad/GSch/Schematic 通过 CST/source-preserving 路线保护未知节点；DISA DSYM JSON/XML 先统一到 DTO，再投影到 Symbol IR，DFOO JSON/XML 先进入 Footprint IR，再按 PC 合同导出 GFTP。发布证据以 Maven/Java 回归、CMake/CTest、本地 PC contract、Windows x64 smoke report 和 dependency audit 为准。
<!-- GSD:architecture-end -->

<!-- GSD:skills-start source:skills/ -->
## Project Skills

No project skills found. Add skills to any of: `.claude/skills/`, `.agents/skills/`, `.cursor/skills/`, or `.github/skills/` with a `SKILL.md` index file.
<!-- GSD:skills-end -->

<!-- GSD:workflow-start source:GSD defaults -->
## GSD Workflow Enforcement

Before using Edit, Write, or other file-changing tools, start work through a GSD command so planning artifacts and execution context stay in sync.

Use these entry points:
- `/gsd-quick` for small fixes, doc updates, and ad-hoc tasks
- `/gsd-debug` for investigation and bug fixing
- `/gsd-execute-phase` for planned phase work

Do not make direct repo edits outside a GSD workflow unless the user explicitly asks to bypass it.
<!-- GSD:workflow-end -->

## 测试文件 Git 管理规则

所有测试源码、测试夹具、快照、覆盖率、测试报告以及其他测试产物是否允许进入 Git 仓库，必须以 `.gitignore` 为唯一准入依据。凡被 `.gitignore` 忽略的测试相关文件或目录，禁止通过 `git add -f`、修改索引或其他方式绕过忽略规则强制入库。

如果测试相关文件已经被 Git 跟踪，但按当前 `.gitignore` 应被忽略，必须仅从索引中清理，例如使用 `git rm --cached -- <path>`，保留本地工作区文件，不得因索引清理删除开发者本地测试资产。

<!-- GSD:profile-start -->
## Developer Profile

> Profile not yet configured. Run `/gsd-profile-user` to generate your developer profile.
> This section is managed by `generate-claude-profile` -- do not edit manually.
<!-- GSD:profile-end -->
