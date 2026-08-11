# Phase 33: Java Client JAR Integration PRD

## Objective

交付 Java 17 客户端 JAR，通过进程 API 调用现有 `kicad-symbol-toolkit-win-x64.exe`。C++ CLI、stdout JSON schema 和退出码合同保持不变。

## Locked Decisions

- Maven 坐标和 Java package：`com.xpeedic.kicad.toolkit:kicad-toolkit-client:1.0.0`。
- 交付独立 shaded JAR 与独立 EXE；不使用 JNI/JNA，不把 EXE 嵌入 JAR。
- 公共 API：`version`、`inspect`、`validate`、`convertToFile`、`convertToDirectory`。
- 默认配置：Java 17、30 秒超时、10 MiB `maxBytes`。
- stdout 只解析合同 JSON，stderr 只作为日志摘要；exit code `1/2/3` 返回结构化结果。
- 启动、超时、中断、协议和输出发布错误通过带类别的 `ToolkitException` 表达。
- 转换结果先写目标同级临时目录，合同验证成功后原子发布；失败不得覆盖最终文件。
- Jackson `3.0.0` 仅作内部实现并通过 Maven Shade relocation 隔离；公共 API 仅使用 JDK 类型。
- 测试使用 JUnit `6.0.1` 和 Maven Surefire `3.5.5`；原定 Surefire `3.6.0` 未发布到 Maven Central。覆盖 fake CLI、真实 C++ CLI、UTF-8 路径、超时和错误码。
- Windows SDK ZIP 包含 JAR、EXE、schema、README、第三方 NOTICE。

## Public API

```java
var config = ToolkitConfig.defaults(executablePath);
var client = new KiCadToolkitClient(config);

ToolkitResult version();
ToolkitResult inspect(Path input, InputFormat format);
ToolkitResult validate(Path input, InputFormat format);
ToolkitResult convertToFile(Path input, InputFormat inputFormat,
                            OutputFormat outputFormat, Path outputFile);
ToolkitResult convertToDirectory(Path input, InputFormat inputFormat,
                                 List<OutputFormat> outputFormats, Path outputDirectory);
```

## Out of Scope

- `import`、`export` 和任意原始 CLI 参数入口。
- Spring、日志框架、进程池、自动重试、运行时下载或 EXE 解压。
- 修改 C++ 格式转换实现或 stdout JSON 合同。

## Acceptance

- `mvn clean verify` 通过，`jar tf` 证明 JAR 不含 EXE，`jdeps` 不显示未打包第三方依赖。
- CMake/CTest 继续通过。
- 真实 Windows x64 JDK 17 smoke 能以单个客户 JAR 调用随包 EXE。
