# C++ Dependency Boundary

本文件记录 v3.0 C++ Core Reimplementation 的供应链边界。Phase 24 默认不自动下载生产依赖，避免在基线阶段把未审计的第三方代码引入仓库；后续阶段启用 FetchContent 或包管理器前必须补齐锁定方式、许可证和 CI 缓存策略。

| Dependency | Intended Use | License | Phase | Current Boundary |
|------------|--------------|---------|-------|------------------|
| CMake | C++20 build, CTest, install/export targets | BSD-3-Clause | 24 | Required tool, not vendored |
| GoogleTest | C++ unit tests and `gtest_discover_tests` | BSD-3-Clause | 24 | Optional `find_package`; FetchContent only with explicit flag |
| Emscripten / embind | WASM JSON-string provider | MIT / University of Illinois/NCSA style | 30 | Toolchain only; `KICAD_INTEROP_CPP_BUILD_WASM=OFF` by default |
| nlohmann/json | Strict JSON DTO parsing/serialization | MIT | 25/29 | Not linked in Phase 24 |
| pugixml | DISA XML import/export | MIT | 28 | Not linked in Phase 24 |
| CLI11 | Full native CLI argument contract | BSD-3-Clause | 29 | Not linked in Phase 24 |

## Rules

- 不在 C ABI、WASM 或动态库边界暴露 STL 类型。
- 所有自动下载必须固定 commit/tag，并在启用前记录许可证、hash 或等效完整性校验。
- 默认本地构建必须能在无网络环境下完成，以便回归验证不依赖外部服务状态。

