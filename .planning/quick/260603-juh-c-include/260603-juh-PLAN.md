# Quick Task 260603-juh: C++ Include 与未使用代码清理工具化

**Date:** 2026-06-03
**Status:** In progress

## Scope

为 v3.0 C++ CLI 子树补齐类似 ESLint 的本地静态检查入口，重点覆盖未使用变量/参数、无用 include 和缺失直接 include。默认构建仍保持 warning 只告警；只有显式打开开关时才把 warning 提升为 error 或启用 clang-tidy。当前任务不安装系统工具，也不扩大到生产依赖或大规模风格重写。

## Tasks

1. 更新 clangd/clang-tidy 配置，让编辑器和可选命令行检查能提示 include 与 unused 问题。
   - Verify: `clangd --check=cpp/src/formats.cpp` 能读取 `cpp/build/compile_commands.json`。

2. 更新 CMake warning 和可选 clang-tidy 开关，覆盖 core、CLI 和测试 target。
   - Verify: `cmake --preset cpp-default` 与 `cmake --build --preset cpp-default` 不破坏默认构建。

3. 更新 C++ README，说明 clangd、clang-tidy、IWYU 的本地使用方式和当前工具可用性。
   - Verify: `ctest --preset cpp-default --output-on-failure` 仍通过；未安装的可选工具只记录为未验证。
