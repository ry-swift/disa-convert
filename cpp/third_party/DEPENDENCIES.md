# C++ Third-Party Dependency Audit

本文档记录 v3.0 C++ CLI 生产树当前允许和实际启用的第三方依赖。依赖状态必须与 `cpp/cmake/KicadInteropDependencies.cmake` 保持一致；发布前若版本、来源、许可证或启用状态变化，必须同步更新本文档。

## Production Dependencies

| Dependency | Version | Status | Source | License | Current Use | Release Risk |
|------------|---------|--------|--------|---------|-------------|--------------|
| `nlohmann/json` | `v3.12.0` | 已启用生产依赖 | `https://github.com/nlohmann/json.git`，CMake `find_package(nlohmann_json 3.12.0)` 或显式 `FetchContent` | MIT | DISA JSON DSYM 解析/序列化，以及后续 JSON 合同扩展的成熟后端 | 发布包需携带 MIT license；CI/cache 必须固定到 `v3.12.0`，避免隐式升级改变 JSON 行为。 |
| `pugixml` | `v1.15` | 已启用生产依赖 | `https://github.com/zeux/pugixml.git`，CMake `find_package(pugixml 1.15)` 或显式 `FetchContent` | MIT | DISA XML DSYM 解析/序列化 | 发布包需携带 MIT license；XML namespace、属性顺序和转义回归必须继续由 CTest 覆盖。 |

默认 configure 不联网拉取依赖；只有显式打开 `-DKICAD_INTEROP_CPP_FETCH_DEPS=ON` 时，CMake 才会通过 `FetchContent` 拉取上述 pinned release。离线发布构建应优先使用已审计的本地包或 CI dependency cache。

## Test-Only Dependencies

| Dependency | Version | Status | Source | License | Current Use | Release Risk |
|------------|---------|--------|--------|---------|-------------|--------------|
| GoogleTest | `5376968f6948923e2411081fd9372e71a59d8e77` | 可选测试依赖，未作为生产链接目标 | `https://github.com/google/googletest.git`，仅当 `KICAD_INTEROP_CPP_FETCH_GTEST=ON` 或本机已有 `GTest::gtest_main` 时启用 | BSD-3-Clause | CTest/GoogleTest discovery；缺失时使用离线 CTest fallback | 不能进入生产 exe 依赖闭包；启用 fetch 时 CI cache 和 license 记录必须同步。 |

## Evaluated But Not Enabled

| Dependency | Version | Status | Source | License | Reason |
|------------|---------|--------|--------|---------|--------|
| CLI11 | 未 pin | 未启用 | `https://github.com/CLIUtils/CLI11` | BSD-3-Clause | 当前手写参数解析器已覆盖 v3.0 PC CLI 合同。若后续引入 CLI11，需要先补 tag/hash、license 打包、Windows smoke、参数错误 JSON parity 和回滚策略。 |

## Release Checklist

- `cpp/cmake/KicadInteropDependencies.cmake` 中的版本、tag 和启用选项与本文档一致。
- 发布产物或随包 NOTICE 包含已启用生产依赖的许可证文本。
- `cmake -S cpp -B cpp/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`、`cmake --build cpp/build`、`ctest --test-dir cpp/build --output-on-failure` 通过。
- Windows x64 smoke 重新证明 dependency cache、Release exe 和 CLI JSON 合同在 Windows 主机上可用。
