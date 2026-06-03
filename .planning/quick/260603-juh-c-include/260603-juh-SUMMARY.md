---
status: complete
completed_at: 2026-06-03
---

# C++ Include 与未使用代码清理工具化总结

## 已完成

- 更新仓库级 `.clangd`，继续限定 `cpp/**` 和 `cpp/build` compilation database，并启用 Include Cleaner 的无用 include 与缺失直接 include 严格诊断。
- 新增 `cpp/.clang-tidy`，提供可选静态检查入口，覆盖 clang diagnostics、clang analyzer、unused 参数/using、unused RAII/返回值和 include-cleaner。
- 更新 `cpp/CMakeLists.txt`，集中管理 core、CLI 和测试 target 的 warning 选项，并新增 `KICAD_INTEROP_CPP_WARNINGS_AS_ERRORS`、`KICAD_INTEROP_CPP_ENABLE_CLANG_TIDY` 两个默认关闭的显式开关。
- 更新 `cpp/README.md`，说明 `clangd --check`、warning-as-error、可选 clang-tidy 和可选 IWYU 的使用方式，并记录当前本机工具可用性。

## 验证

- `clangd --check=cpp/src/formats.cpp` 通过，确认读取 `cpp/build/compile_commands.json` 且 0 errors。
- `cmake --preset cpp-default` 通过。
- `cmake --build --preset cpp-default` 通过。
- `ctest --preset cpp-default --output-on-failure` 通过，50/50。
- `git diff --check` 通过。
- `cmake -S cpp -B /private/tmp/kicad-interop-clang-tidy-check -DKICAD_INTEROP_CPP_ENABLE_CLANG_TIDY=ON` 按预期失败，错误明确提示 `clang-tidy` 不在 `PATH`。

## 注意

- 当前本机 `clang-tidy` 和 `include-what-you-use` 未安装，因此没有实际运行 clang-tidy 或 IWYU 扫描。
- 工作区已有多项未提交改动；本次只补充静态检查配置、README 与 GSD quick 记录，没有创建 git commit。
