# KiCad Interop C++ CLI

这是 v3.0 PC 交付范围内唯一保留的生产代码子树。开发 target 固定为：

```text
kicad-symbol-toolkit
```

发布产物覆盖 Windows x86_64/ARM64、UOS V20 桌面版 x86_64/ARM64 和银河麒麟 V10 桌面版 x86_64/ARM64；不同目标机必须分别原生构建，不能交叉复制或改名冒充。

## Build

默认构建不联网拉取生产依赖，要求本机已经安装 `nlohmann_json 3.12.0` 和 `pugixml 1.15`。发布验证应优先使用干净 build 目录或 CMake preset，不要复用已经带 `_deps/` cache 的旧 `cpp/build` 作为可复现证据：

```bash
cmake --preset cpp-default
cmake --build --preset cpp-default
ctest --preset cpp-default
```

如果本机安装了 GoogleTest，CMake 会使用 `GTest::gtest_main` 和 `gtest_discover_tests`；否则使用离线 CTest fallback。需要 FetchContent 时显式启用：

```bash
cmake --preset cpp-fetch-deps
cmake --build --preset cpp-fetch-deps
ctest --preset cpp-fetch-deps
```

仅 GoogleTest 需要联网获取时，可在已有生产依赖的环境中额外传入 `-DKICAD_INTEROP_CPP_FETCH_GTEST=ON`。生产依赖和测试依赖的版本、来源和许可证记录见 `cpp/third_party/DEPENDENCIES.md`。

仓库级 `.clangd` 已限定在 `cpp/**` 生效，并优先读取 `cpp/build/compile_commands.json`。首次打开项目或清理构建目录后，先运行一次 configure/build，让编辑器拿到 C++20、include path 和 CMake target 配置。

Windows release gate 必须在与 `-Arch` 一致的真实 Windows 主机运行：

```powershell
.\scripts\windows-cpp-release-smoke.ps1 -Arch x64 -FetchDeps
.\scripts\windows-cpp-release-smoke.ps1 -Arch ARM64 -FetchDeps
```

Windows x86_64 发布主机还必须在 `PATH` 中提供同架构 JDK 8+ 的 `java` / `javac`。该门禁会以 Java 8 目标编译归档内示例，并通过示例实际调用解包后的 CLI；Windows ARM64 不重复这项跨语言 smoke。

UOS/麒麟 release gate 必须在对应真实桌面系统和目标 CPU 上运行。第一个位置参数声明目标发行版；脚本会从系统文件自动识别并要求与参数一致，再用 `uname -m` 选择固定包名：

发布主机必须预装 `python3`、`cmake`、支持 C++20 的编译器、`ctest`、`file`、`readelf`、`ldd`、`sha256sum` 和 `tar`。UOS V20 x86_64 还必须在 `PATH` 中提供同架构 JDK 8+ 的 `java` / `javac`，用于编译归档内示例并通过示例实际调用解包后的 CLI；其余三个 Linux 目标不重复这项跨语言 smoke。若使用 `--fetch-deps`，还必须允许 CMake 获取固定版本依赖。

```bash
scripts/linux-cpp-release-smoke.sh uos-v20 --fetch-deps
scripts/linux-cpp-release-smoke.sh kylin-v10 --fetch-deps
```

两条脚本都执行干净 Release build、完整 CTest、version、inspect、validate、DSYM→GSYM、DFOO→GFTP、0-3 退出码、中文与空格路径、`--max-bytes` 和失败不覆盖 smoke，以及架构/动态依赖审计、包内和归档 SHA-256、解包 version/inspect 复跑。Windows x86_64 与 UOS V20 x86_64 还会编译并运行解包后的 `ProcessBuilderExample.java`，报告中的 `javaProcessBuilderGate` 必须为 `pass`；其他目标明确记录 `not-required`。归档固定包含 `bin/` CLI、stdout schema、客户指南、Java 示例、NOTICE 和覆盖前五者的 `SHA256SUMS`。只有全部阶段通过才生成 `status: pass` 报告；其他主机不能生成替代证据。

## Static Analysis

默认 CMake 构建只打开 warning，不把 warning 作为 error。需要把 compiler warning 升级为门禁时显式配置：

```bash
cmake -S cpp -B cpp/build -DKICAD_INTEROP_CPP_WARNINGS_AS_ERRORS=ON
cmake --build cpp/build
```

`.clangd` 已启用 Include Cleaner 的 `UnusedIncludes: Strict` 和 `MissingIncludes: Strict`，用于在编辑器和 `clangd --check` 中提示无用 include 与缺失直接 include。仓库根目录下可运行代表性检查：

```bash
clangd --check=cpp/src/formats.cpp
```

`cpp/.clang-tidy` 提供可选命令行静态检查入口，覆盖 clang diagnostics、clang analyzer、unused 参数/using、unused RAII/返回值以及 include-cleaner。默认构建不会运行 clang-tidy；如果本机已安装，可显式开启：

```bash
cmake -S cpp -B cpp/build -DKICAD_INTEROP_CPP_ENABLE_CLANG_TIDY=ON
cmake --build cpp/build
```

如果开启该开关但 `clang-tidy` 不在 `PATH`，CMake 会直接报错并提示关闭开关或安装工具。2026-06-03 在当前本机检查结果为：`clangd` 可用，`clang-tidy` 和 `include-what-you-use` 未安装，因此本仓库不把它们作为默认构建前置条件。

如需做更严格的 include-what-you-use 审计，可在安装 IWYU 后基于已有 compilation database 单文件运行：

```bash
include-what-you-use -p cpp/build cpp/src/formats.cpp
```

## Boundary

- 生产入口只有进程级 CLI target `kicad-symbol-toolkit`。
- 本仓库不生产 Java JAR；客户在自有 JAR 内通过进程 API 调用相应平台 CLI。
- C++ core library 只服务 CLI 和 C++ 测试，不声明稳定 SDK ABI。
- 不保留 Node sidecar、Web/API、TypeScript package、WASM target 或 C ABI dynamic library。
- stdout JSON、stderr 摘要和 exit code 仍按 PC 集成合同保持稳定。

## Supported Inputs

当前 C++ CLI 回归覆盖：

- `.kicad_sym`
- `.kicad_sch`
- `gsch_symbol_lib`
- DISA JSON/XML DSYM
- DISA JSON/XML DFOO
- 内部 Symbol/Schematic IR JSON artifact

DFOO footprint 的 PC 合同输出是 `gftp-footprint` / `.gftp`；`kicad-footprint` 和 `footprint-ir-json` 仍只作为 C++ 内部验证能力。

KiCad/GSch/DISA 未知字段和未来节点必须通过 CST/source-preserving 路径保留或显式诊断，不能静默丢弃。
