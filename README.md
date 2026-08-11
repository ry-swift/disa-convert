# C++ CLI 与 Java 客户端架构

## 目标

本仓库的 v3.0 PC 交付核心是 Windows x64 原生 C++ CLI `kicad-symbol-toolkit-win-x64.exe`，并提供 Java 17 shaded JAR 作为正式 stdout JSON 合同的进程适配层。KiCad S-expression CST、typed AST 和 Domain IR 仍是语义真相；Web、API、Node、TypeScript package、WASM 和跨语言 C ABI 都已经退出生产路径。

## 目录职责

| 目录/文件 | 职责 |
| --- | --- |
| `cpp/` | C++20/CMake 原生 CLI、核心解析/IR/导出实现和 CTest/GoogleTest 测试。 |
| `cpp/cli/` | 进程级 CLI 参数解析、输入加载、stdout JSON 和退出码合同。 |
| `cpp/include/kicad_interop/` | C++ core 内部公共头文件；仅服务 CLI 和 C++ 测试，不对外承诺 SDK ABI。 |
| `cpp/src/` | S-expression、KiCad symbol/schematic、GSch、DISA、导出和语义 diff 实现。 |
| `cpp/tests/` | host-side C++ 回归测试和 CLI contract 测试。 |
| `cpp/cmake/` | CMake 依赖边界、CTest helper 和 CLI 结果断言脚本。 |
| `cpp/contracts/` | PC stdout JSON schema 等机器可校验合同资产。 |
| `java/` | Java 17 阻塞客户端、fake/真实 CLI 回归、shaded JAR 和第三方依赖审计。 |
| 根目录 fixtures | `tlp250.kicad_sym`、`4xxx`、`74xGxx`、`video_schlib_VCC.*.dsym`、`MY-STM32/` 等冻结输入样例。 |
| `docs/` | PC 端使用指南，包含集成合同、release gate 和 Windows smoke 入口。 |
| `scripts/` | C++ Windows smoke 与 Java SDK smoke/package 辅助脚本。 |
| `.planning/` | GSD 历史、决策和验证记录；只作为项目记忆，不是生产代码。 |

## 数据流

```text
input file
  -> cpp/cli/input_loader
  -> format detection and source guards
  -> S-expression / DISA parser
  -> typed AST
  -> Domain IR
  -> command route
  -> artifact writer or inline stdout artifact summary
  -> stdout JSON + process exit code
```

业务真相只存在于 CST/AST/IR 和 source-preserving parser/exporter 中。CLI stdout JSON、文本 artifact、diagnostics 和 metrics 都从这些模型派生。

当前 C++ 内部边界：

- `formats` 注册格式、kind、导入/导出能力和 compare-source 支持面。
- `command_pipeline` 统一处理 inspect/convert 路由、跨 kind 阻断和 artifact 输出。
- symbol、schematic、footprint 各自通过领域 adapter 转成 `CliResult`，避免 CLI 层理解格式细节。
- DISA JSON/XML DSYM 先落到 `DisaSymbolPackage` DTO，再进入 Symbol IR；DFOO footprint 进入 Footprint IR 后按 PC 合同导出 `gftp-footprint`，`.kicad_mod` 和 footprint IR JSON 仍只作为内部能力和回归覆盖。

## 入口策略

- 格式处理的唯一生产入口是进程级 CLI：`kicad-symbol-toolkit` CMake target 和 Windows 发布名 `kicad-symbol-toolkit-win-x64.exe`。
- PC 宿主通过 executable + argument array 调用 CLI，不拼接 shell 字符串。
- Java 客户可使用 `com.xpeedic.kicad.toolkit:kicad-toolkit-client:1.0.0`；该 JAR 只封装进程合同，不是进程内格式 SDK。
- 不暴露进程内格式 SDK、Node provider、API server、WASM component、C ABI dynamic library 或 in-process PC library。
- C++ core library 是 CLI 内部复用单元，不作为稳定二进制 ABI 承诺。

Java 客户端构建和使用说明见 `java/README.md`；Windows SDK 使用
`scripts/windows-java-sdk-smoke.ps1` 在真实 Windows x64 + JDK 17 主机生成。

## 验证边界

本地验证以 CMake/CTest 为准。默认 configure 不联网拉取生产依赖，要求本机已经安装 `nlohmann_json 3.12.0` 和 `pugixml 1.15`：

```bash
cmake -S cpp -B cpp/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

干净环境或 CI dependency cache 尚未预置依赖时，显式使用 pinned FetchContent preset：

```bash
cmake --preset cpp-fetch-deps
cmake --build --preset cpp-fetch-deps
ctest --preset cpp-fetch-deps
```

测试覆盖：

- S-expression tokenizer/parser/printer。
- `.kicad_sym`、`.kicad_sch`、GSch 和 DISA fixture 导入。
- IR JSON、KiCad/GSch/DISA artifact 导出。
- `--compare-source` semantic diff guard。
- CLI stdout JSON、help/version、参数错误、IO 错误和 unsupported format 边界。
- PC stdout JSON schema 合同资产：`cpp/contracts/pc-stdout.schema.json`。

Windows x64 发布前还必须在真实 Windows x64 主机上构建 Release target，并运行 `scripts/windows-cpp-release-smoke.ps1 -FetchDeps` 完成 smoke；PC 侧完整集成与验收要求见 `docs/pc端使用指南.md`。
