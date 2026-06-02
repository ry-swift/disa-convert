# KiCad Interop C++ CLI

这是 v3.0 PC 交付范围内唯一保留的生产代码子树。目标产物是原生 C++ CLI：

```text
kicad-symbol-toolkit-win-x64.exe
```

## Build

默认构建不联网拉取依赖：

```bash
cmake -S cpp -B cpp/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

如果本机安装了 GoogleTest，CMake 会使用 `GTest::gtest_main` 和 `gtest_discover_tests`；否则使用离线 CTest fallback。需要 FetchContent 时显式启用：

```bash
cmake -S cpp -B cpp/build -DKICAD_INTEROP_CPP_FETCH_GTEST=ON
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

仓库级 `.clangd` 已限定在 `cpp/**` 生效，并优先读取 `cpp/build/compile_commands.json`。首次打开项目或清理构建目录后，先运行一次 configure/build，让编辑器拿到 C++20、include path 和 CMake target 配置。

## Boundary

- 生产入口只有进程级 CLI target `kicad-symbol-toolkit`。
- C++ core library 只服务 CLI 和 C++ 测试，不声明稳定 SDK ABI。
- 不保留 Node sidecar、Web/API、TypeScript package、WASM target 或 C ABI dynamic library。
- stdout JSON、stderr 摘要和 exit code 仍按 PC 集成合同保持稳定。

## Supported Inputs

当前 C++ CLI 回归覆盖：

- `.kicad_sym`
- `.kicad_sch`
- `gsch_symbol_lib`
- DISA JSON/XML DSYM
- 内部 Symbol/Schematic IR JSON artifact

KiCad/GSch/DISA 未知字段和未来节点必须通过 CST/source-preserving 路径保留或显式诊断，不能静默丢弃。
