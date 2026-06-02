# KiCad Interop C++ Core Baseline

这是 v3.0 C++ Core Reimplementation 的 Phase 24 基线子树。当前目标是固定构建、测试、CLI、C ABI 和 WASM 边界，不声明已经追平 TypeScript 解析/序列化语义。

## Build

```bash
pnpm run configure:cpp
pnpm run build:cpp
pnpm run test:cpp
```

`configure:cpp` 和 `build:cpp` 会默认生成 `cpp/build/compile_commands.json`。仓库级 `.clangd` 已限定在 `cpp/**` 生效，clangd 会优先读取这份 compilation database；首次打开项目或清理构建目录后，先运行一次上述任一脚本，让编辑器拿到 C++20、include path 和 CMake target 配置。

默认配置不联网拉取依赖。如果本机已安装 GoogleTest，CMake 会使用 `GTest::gtest_main` 和 `gtest_discover_tests`；否则使用离线 CTest fallback。需要 FetchContent 时显式启用：

```bash
cmake -S cpp -B cpp/build -DKICAD_INTEROP_CPP_FETCH_GTEST=ON
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

## Boundary

- C++ source-level API 可使用 `std::string` / `std::vector`。
- 动态库、Node native、WASM 和未来 PC in-process 集成都只能通过 UTF-8 JSON 字符串或 C ABI facade。
- `cpp-native` / `cpp-wasm` provider 目前只注册为 experimental placeholder；默认 provider 仍是 `current-typescript`。

## Current Limits

Phase 24 只检测文档根 envelope 并输出 DTO 形状。完整 S-expression CST、AST/IR、serializer、semantic diff、DISA import/export、native CLI/API provider 和 WASM provider 会在 Phase 25-31 逐步实现。
