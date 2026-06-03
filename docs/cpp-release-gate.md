# C++ Release Gate

本文档定义 v3.0 `kicad-symbol-toolkit-win-x64.exe` 发布前必须具备的证据。当前生产路径已经收敛为原生 C++ CLI，不再使用 pnpm、Node sidecar、Web/API、旧 TS 对照、WASM 或 C ABI 作为 release gate。

## 本地 C++ 门禁

在开发机上运行：

```bash
cmake -S cpp -B cpp/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

通过条件：

- CTest/GoogleTest 全部通过。
- `kicad-symbol-toolkit` target 可构建。
- CLI help/version 输出 `schemaVersion:"1.0"` 且 exit code 为 `0`。
- fixture matrix 覆盖 `tlp250.kicad_sym`、`4xxx`、`74xGxx`、`video_schlib_VCC.json.dsym`、`video_schlib_VCC.xml.dsym`、`MY-STM32/MY-STM32.kicad_sch`、`BUSPCI.json.dfoo` 和 `BUSPCI.xml.dfoo`。
- 参数错误、解析/导出失败和 IO/path 错误仍分别保持 exit code `2`、`1`、`3`。

## Windows x64 smoke

Windows 证据必须在 Windows x64 主机上运行。详见 `docs/windows-cpp-release-smoke.md`。

通过条件：

- Release target 生成 `dist-cpp\kicad-symbol-toolkit-win-x64.exe`。
- `ctest --test-dir cpp/build-win -C Release --output-on-failure` 全部通过。
- smoke transcript 记录 help/version、fixture 成功路径和 exit code `1/2/3` 失败路径。
- `platform` 为 Windows x64；macOS/Linux 结果不能替代 Windows pass 证据。

## 证据路径

| Evidence | Source |
|----------|--------|
| Local C++ release gate | CMake configure/build/CTest transcript |
| Windows x64 smoke | Windows build + CTest + CLI smoke transcript |
| Windows runbook | `docs/windows-cpp-release-smoke.md` |
| PC integration contract | `docs/pc-integration-contract.md` |
| Dependency audit | `cpp/third_party/DEPENDENCIES.md` |

## Dependency Audit

当前签收结论：C++ 生产树已启用 `nlohmann/json v3.12.0` 和 `pugixml v1.15`；CLI11 未启用，GoogleTest 只作为可选测试依赖。默认 CMake configure 不联网拉取依赖，只有显式打开 `KICAD_INTEROP_CPP_FETCH_DEPS` 或 `KICAD_INTEROP_CPP_FETCH_GTEST` 时才使用 pinned `FetchContent`。

发布前必须确认 `cpp/third_party/DEPENDENCIES.md` 与实际 CMake dependency target 一致，并把已启用生产依赖的 license 文本纳入发布包或 NOTICE。

## 签收条件

发布前必须同时满足：

- 本地 CMake/CTest release gate 通过。
- Windows x64 smoke pass 证据存在。
- PC 文档只把 `kicad-symbol-toolkit-win-x64.exe` 作为出货调用入口。
- dependency audit 记录候选依赖版本、许可证、来源 URL 和启用状态。
- rollback 规则明确：失败时暂停发布原生 exe，修复 C++ CLI 后重新运行本地和 Windows 门禁。
