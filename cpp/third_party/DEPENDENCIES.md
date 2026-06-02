# C++ Dependency Boundary

本文件记录 v3.0 C++ Core Reimplementation 的供应链边界。Phase 30 仍不自动下载生产依赖，避免把未审计的第三方代码引入 PC 出货链路；后续启用 FetchContent、包管理器或 vendored header 前必须补齐锁定方式、许可证、hash 或等效完整性校验，以及 CI 缓存策略。

| Dependency | Intended Use | License | Phase | Current Boundary |
|------------|--------------|---------|-------|------------------|
| CMake / CTest | C++20 build, CTest, install/export targets | BSD-3-Clause | 24 | Required tool, not vendored; CTest is used by the local release gate |
| GoogleTest | C++ unit tests and `gtest_discover_tests` | BSD-3-Clause | 24 | Optional `find_package`; FetchContent is OFF by default and test-only |
| Emscripten / embind | WASM JSON-string provider | MIT / University of Illinois/NCSA style | 30 | Toolchain only; `KICAD_INTEROP_CPP_BUILD_WASM=OFF` by default |
| nlohmann/json | Strict JSON DTO parsing/serialization | MIT | 25/29 | Not linked in Phase 30; DISA JSON uses a fixture-scoped internal parser until production dependency pin/audit is approved |
| pugixml | DISA XML import/export | MIT | 28 | Not linked in Phase 30; DISA XML uses a fixture-scoped internal parser until production dependency pin/audit is approved |
| CLI11 | Full native CLI argument contract | BSD-3-Clause | 29 | Not linked in Phase 30; current CLI parser remains project-local |

## Rules

- 不在 C ABI、WASM 或动态库边界暴露 STL 类型。
- 所有自动下载必须固定 commit/tag，并在启用前记录许可证、hash 或等效完整性校验。
- 默认本地构建必须能在无网络环境下完成，以便回归验证不依赖外部服务状态。

## Phase 28 DISA Decision

- DISA JSON/XML support in Phase 28 intentionally avoids new production dependencies to keep offline C++ CLI builds reproducible.
- Before widening DISA parsing beyond the checked fixture subset, enable and pin `nlohmann/json` and `pugixml` with exact versions, license records and CI cache/integrity strategy.

## Phase 30 Audit

Official candidates were rechecked on 2026-06-02 before Phase 30 final gate documentation:

| Dependency | Candidate / Pin | License | Source | Activation State | Risk Notes |
|------------|-----------------|---------|--------|------------------|------------|
| CLI11 | v2.6.2 | BSD-3-Clause | https://github.com/CLIUtils/CLI11/releases/tag/v2.6.2 | Candidate only; not linked into production or tests | Good fit for richer CLI semantics, but enabling it would change argument parsing behavior and requires fixture parity plus offline header/cache pinning. |
| nlohmann/json | v3.12.0 | MIT | https://github.com/nlohmann/json/releases/tag/v3.12.0 | Candidate only; not linked into production | Suitable for strict DTO JSON, but current DISA JSON fixture parser keeps default builds offline; enabling requires exact archive/hash and schema regression coverage. |
| pugixml | v1.15 | MIT | https://github.com/zeux/pugixml/releases/tag/v1.15 | Candidate only; not linked into production | Suitable for DISA XML broadening; enabling requires source archive/hash, XML entity/size-limit review and mixed DSYM directory regressions. |
| GoogleTest | Candidate v1.17.0; current optional FetchContent pin `5376968f6948923e2411081fd9372e71a59d8e77` | BSD-3-Clause | https://github.com/google/googletest/releases/tag/v1.17.0 | Test-only; `find_package` preferred, FetchContent only when `KICAD_INTEROP_CPP_FETCH_GTEST=ON` | Current default build remains offline and falls back to CTest execution when GTest is unavailable. Before enabling FetchContent in release CI, replace the raw commit with an approved tag/hash policy or document why the commit pin is retained. |
| CTest | Bundled with CMake 3.24+ toolchain | BSD-3-Clause | https://cmake.org/ | Active test runner, not vendored | Required local release gate dependency; no project vendoring or runtime PC distribution impact. |

Phase 30 decision: no new production dependency is enabled. This keeps `pnpm run release:cpp` and default CMake builds reproducible without network access after local toolchain setup. Production adoption of CLI11, nlohmann/json or pugixml is deferred until a later phase proves pinning, license packaging, offline cache behavior and semantic parity.
