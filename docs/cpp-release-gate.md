# C++ Release Gate

本文档定义 v3.0 `kicad-symbol-toolkit-win-x64.exe` 发布前必须具备的证据。Phase 30 通过前，TypeScript/Web/API/Node/WASM 路径仍只能作为历史实现或迁移期 oracle；Phase 31 decommission 只能在本页门禁全部通过后开始。

## 本地 C++ 门禁

在开发机上运行：

```bash
pnpm run release:cpp
```

该命令聚合：

- `pnpm run test:cpp`
- `pnpm run oracle:cpp`
- `pnpm run validate:schematic -- --require-kicad-cli`
- `node scripts/cpp-release-matrix.mjs`

通过条件：

- CTest/GoogleTest 全部通过。
- C++/TypeScript oracle 顶层 `ok:true`。
- KiCad schematic validation 通过 `cpp-schematic-export` 和 KiCad CLI readback。
- `.planning/validation/cpp-release-matrix-report.json` 为 `status:"pass"`，并覆盖 frozen fixture matrix。

## Windows x64 smoke

Windows 证据必须在 Windows x64 主机上运行：

```powershell
pnpm run pc:cpp:win-smoke -- --require-windows --exe dist-cpp\kicad-symbol-toolkit-win-x64.exe
```

通过条件：

- `.planning\validation\windows-cpp-smoke-report.json` 为 `status:"pass"`。
- `platform.os` 为 `win32`，`platform.arch` 为 `x64`。
- help/version 阶段通过。
- 成功阶段覆盖 `tlp250.kicad_sym`、`4xxx`、`74xGxx`、`video_schlib_VCC.json.dsym`、`video_schlib_VCC.xml.dsym` 和 `MY-STM32/MY-STM32.kicad_sch`。
- 失败阶段证明 exit code `1`、`2`、`3` 仍保持区分。

macOS/Linux 上的 `status:"skipped"` 只能证明脚本不会伪造 Windows 证据，不能替代 Windows x64 pass 报告。

## 证据路径

| Evidence | Report |
|----------|--------|
| Local C++ release gate | `.planning/validation/cpp-release-matrix-report.json` |
| KiCad schematic readback | `.planning/validation/schematic-roundtrip-report.json` |
| Windows x64 smoke | `.planning/validation/windows-cpp-smoke-report.json` |
| Windows runbook | `docs/windows-cpp-release-smoke.md` |
| PC integration contract | `docs/pc-integration-contract.md` |

报告文件属于本地验证产物，默认不入库；发布评审时应把报告内容或 CI artifact 附到 release evidence 中。

## 签收条件

Phase 30 可进入最终签收时必须同时满足：

- `pnpm run release:cpp` 通过。
- Windows x64 smoke pass 报告存在。
- PC 文档只把 `kicad-symbol-toolkit-win-x64.exe` 作为出货调用入口。
- dependency audit 记录 CLI11、nlohmann/json、pugixml、GoogleTest/CTest 的版本、许可证、来源 URL 和启用状态。
- rollback 规则明确：失败时暂停发布，使用 TypeScript oracle 定位差异，不把旧 Node/Web/API/WASM 路径静默切回出货入口。

## Phase 31 decommission

只有 Phase 30 全部签收后，Phase 31 decommission 才能删除非 CLI 交付路径。删除范围必须以 Phase 31 计划为准，保留 fixtures、PC docs、C++ source/tests、GSD history 和 CMake tooling。
