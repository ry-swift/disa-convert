# Monorepo Architecture

## 目标

本仓库按 KiCad 互操作领域拆成 npm workspaces。`KiCad IR` 仍是业务真相，Web、API、CLI、SVG、PixiJS 和 DISA 都只是围绕 IR 的输入、输出或投影。

根包 `kicad-symbol-web-renderer` 只负责 npm workspaces 编排，不再提供旧 public API 入口。对外和跨模块代码应直接使用 `@kicad-interop/*` workspace 包，CLI 入口由 `apps/cli` 提供。

## 目录职责

| 目录 | 职责 |
| --- | --- |
| `packages/sexpr` | S-expression tokenizer/parser/printer，不理解 KiCad 语义。 |
| `packages/kicad-core` | KiCad 通用 CST 工具、文档根识别、通用几何/样式类型。 |
| `packages/kicad-symbol` | `.kicad_sym`、`gsch_symbol_lib`、Symbol AST/IR、serializer、semantic diff、DISA 子域。 |
| `packages/kicad-schematic` | `.kicad_sch`、Schematic AST/IR、serializer、edit、netgraph、security、validation。 |
| `packages/sdk` | 跨端 facade，聚合 symbol/schematic/DISA 的 parse、inspect、export 和 runtime/API DTO。 |
| `apps/api` | Fastify API、worker pool、parser provider。只能调用 SDK 或明确的领域包。 |
| `apps/cli` | CLI runner/bin 与 PC sidecar/exe 入口，stdout JSON 和退出码合同保持稳定。 |
| `apps/web` | Vue/Pixi/SVG 工作台、API client、renderers、export helpers、shared UI。 |

## 依赖方向

允许方向：

```text
apps/web ─┐
apps/api ─┼──> packages/sdk ───> packages/kicad-schematic ───> packages/kicad-symbol
apps/cli ─┘          │                       │                         │
                     └───────────────────────┴──────────────> packages/kicad-core
                                                             packages/sexpr
```

禁止方向：

- `packages/sexpr` 不依赖任何 KiCad、Web、Node app 或 DOM 能力。
- `packages/kicad-core` 不依赖 `symbol`、`schematic`、`sdk` 或任何 `apps/*`。
- `packages/kicad-symbol` 不依赖 `schematic`、`sdk` 或任何 `apps/*`。
- `packages/kicad-schematic` 可以依赖 symbol 类型和 embedded `lib_symbols` 解析能力，但不依赖 `sdk` 或 `apps/*`。
- 所有 `packages/*` 都禁止依赖 `apps/*`。
- Web 渲染层不得静态引入 parser/materializer 重逻辑；导入和导出优先走 `apps/api` 的 API client 或已在浏览器边界显式允许的类型投影。

## 数据流

1. 输入文本先进入 `packages/sexpr`，得到只描述括号、atom、字符串和 span 的 CST。
2. `packages/kicad-core` 识别根节点和通用 KiCad 字段结构。
3. `packages/kicad-symbol` 或 `packages/kicad-schematic` 将 CST 转成领域 AST，再投影成对应 IR。
4. `packages/sdk` 根据格式自动路由，向 Web、API、CLI 和 PC sidecar 暴露稳定 DTO、diagnostics、metrics 和 artifact。
5. `apps/web` 只持有工作台状态和渲染投影；SVG/PixiJS 不成为业务真相。
6. `apps/api` 通过 worker pool 隔离解析/序列化任务，并统一资源上限、diagnostics 和 provider catalog。
7. `apps/cli` 复用 SDK 生成 stdout JSON、文件 artifact 和稳定退出码。

## 入口策略

- 不保留根 `src/` 兼容入口；根包没有 `main`、`module`、`types`、`exports` 或 `bin`。
- 领域代码使用 `@kicad-interop/sexpr`、`@kicad-interop/core`、`@kicad-interop/symbol`、`@kicad-interop/schematic`、`@kicad-interop/sdk`。
- `@kicad-interop/symbol` 拥有 DISA 子域；`@kicad-interop/symbol/disa` 是语义子入口。
- CLI/PC sidecar 使用 `@kicad-interop/cli`，构建产物位于 `apps/cli/dist`。
- `apps/api` 和 `apps/web` 作为应用入口，不通过根包 facade 导出。

## 验证边界

`tests/package-boundary.test.ts` 覆盖：

- 根包 orchestration-only 约束。
- workspace package exports。
- workspace package、web、PC build 脚本职责拆分。
- workspace package 源码禁止 Web、DOM download 和 Node filesystem 泄漏。
- core/symbol/schematic/sdk 的依赖方向 guard。
- workspace SDK facade 的 symbol、GSch、schematic parse/export smoke。
