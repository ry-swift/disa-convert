# C++ Third-Party Dependency Audit

本文档记录 v3.0 C++ CLI 生产树当前允许和实际启用的第三方依赖。依赖状态必须与 `cpp/cmake/DisaConverterDependencies.cmake` 保持一致；发布前若版本、来源、许可证或启用状态变化，必须同步更新本文档。

## Production Dependencies

| Dependency | Version | Status | Source | License | Current Use | Release Risk |
|------------|---------|--------|--------|---------|-------------|--------------|
| `nlohmann/json` | `v3.12.0` | 已锁定保留 | `https://github.com/nlohmann/json.git`，CMake `find_package(nlohmann_json 3.12.0)` 或显式 `FetchContent` | MIT | stdout JSON 合同的锁定依赖；不再用于 DISA 输入解析 | 发布包需携带 MIT license；CI/cache 必须固定到 `v3.12.0`。 |
| `pugixml` | `v1.15` | 已启用生产依赖 | `https://github.com/zeux/pugixml.git`，CMake `find_package(pugixml 1.15)` 或显式 `FetchContent` | MIT | DISA XML DSYM/DFOO 解析与自动识别 | 发布包需携带 MIT license；危险 XML 构造和 namespace 回归必须由 CTest 覆盖。 |

默认 configure 不联网拉取依赖；只有显式打开 `-DDISA_CONVERTER_CPP_FETCH_DEPS=ON` 时，CMake 才会通过 `FetchContent` 拉取上述 pinned release。离线发布构建应优先使用已审计的本地包或 CI dependency cache。

## Release Checklist

- `cpp/cmake/DisaConverterDependencies.cmake` 中的版本、tag 和启用选项与本文档一致。
- 发布产物或随包 NOTICE 包含已启用生产依赖的许可证文本。
- `cmake -S cpp -B cpp/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`、`cmake --build cpp/build`、`ctest --test-dir cpp/build --output-on-failure` 通过。
- Windows x64 smoke 重新证明 dependency cache、Release exe 和 CLI JSON 合同在 Windows 主机上可用。
