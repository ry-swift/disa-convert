# Phase 33: Java Client JAR Integration - Context

**Gathered:** 2026-08-11
**Status:** Ready for planning
**Source:** PRD Express Path (`33-PRD.md`)

<domain>
## Phase Boundary

在现有 Windows x64 C++ CLI 之上交付 Java 17 shaded 客户端 JAR、客户 SDK 包和真实进程集成回归。Java 层只负责安全启动、合同解析、超时、临时输出发布和错误映射，不复制或修改 C++ 格式转换逻辑。

</domain>

<decisions>
## Implementation Decisions

### API 与版本
- Maven 坐标和 Java package 固定为 `com.xpeedic.kicad.toolkit:kicad-toolkit-client:1.0.0`。
- 公共 API 固定为 `version`、`inspect`、`validate`、`convertToFile`、`convertToDirectory`。
- 公共 DTO 只暴露 JDK 类型；`document` 使用 `Object` / `Map` / `List`。

### 进程与文件边界
- 使用 `ProcessBuilder(List<String>)` 和绝对路径；stdout/stderr 分离，禁止 shell 拼接。
- 默认超时 30 秒、`maxBytes` 10 MiB；超时或中断必须终止进程并清理资源。
- 转换写入目标同级临时目录，合同成功后原子发布；任何失败不得覆盖最终文件。

### 构建与依赖
- JDK 17 + Maven；Jackson `3.0.0` 内部 shade/relocate，客户无需额外 Java 依赖。
- JUnit `6.0.1`、Compiler Plugin `3.14.1`、Surefire `3.5.5`、Shade Plugin `3.6.2`；原计划的 Surefire `3.6.0` 未发布到 Maven Central。
- JAR 与 EXE 独立交付，不使用 JNI/JNA，不把 EXE 嵌入 JAR。

### the agent's Discretion
- 在不扩大公共 API 的前提下决定 Java 源文件拆分、内部 JSON 映射和测试 helper 组织。
- 决定 Maven shade 的具体过滤与 manifest 配置，但必须保留第三方许可证并避免类型泄漏。

</decisions>

<canonical_refs>
## Canonical References

### CLI 合同
- `docs/pc端使用指南.md` — 进程参数、stdout/stderr、exit code、输出路径和安全边界。
- `cpp/contracts/pc-stdout.schema.json` — Java DTO 必须映射的机器合同。
- `cpp/cli/main.cpp` — 实际 CLI 参数、输出和退出行为。

### 发布与依赖
- `scripts/windows-cpp-release-smoke.ps1` — Windows x64 真实 EXE smoke 和报告模式。
- `cpp/third_party/DEPENDENCIES.md` — 依赖 pin、许可证、离线构建和发布审计惯例。

</canonical_refs>

<specifics>
## Specific Ideas

- SDK ZIP 固定包含 `lib/kicad-toolkit-client-1.0.0.jar`、`bin/kicad-symbol-toolkit-win-x64.exe`、stdout schema、README 和第三方 NOTICE。
- fake CLI 应是 Java 测试 helper，以便跨平台验证参数、UTF-8、超时和输出发布，不依赖 shell 脚本。

</specifics>

<deferred>
## Deferred Ideas

- `import`、`export`、任意原始参数入口、异步执行器、Spring、日志框架、进程池、自动重试、运行时下载和 EXE 解压。

</deferred>

---

*Phase: 33-java-client-jar-integration*
*Context gathered: 2026-08-11 via PRD Express Path*
