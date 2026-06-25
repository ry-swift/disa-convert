# C++ Release Gate

本文档定义 v3.0 `kicad-symbol-toolkit-win-x64.exe` 发布前必须具备的证据。当前生产路径已经收敛为原生 C++ CLI，不再使用 pnpm、Node sidecar、Web/API、旧 TS 对照、WASM 或 C ABI 作为 release gate。

## 本地 C++ 门禁

本地门禁必须使用可复现的 build 目录。不要把已经缓存过 `KICAD_INTEROP_CPP_FETCH_DEPS=ON`
或 `_deps/` 的旧 `cpp/build` 目录当作干净发布证据。

本机已安装生产依赖时运行：

```bash
cmake --preset cpp-default
cmake --build --preset cpp-default
ctest --preset cpp-default
```

干净环境或 CI dependency cache 尚未预置 `nlohmann_json 3.12.0` 和 `pugixml 1.15` 时，显式使用
pinned FetchContent preset：

```bash
cmake --preset cpp-fetch-deps
cmake --build --preset cpp-fetch-deps
ctest --preset cpp-fetch-deps
```

通过条件：

- CTest/GoogleTest 全部通过。
- `kicad-symbol-toolkit` target 可构建。
- CLI help/version 输出 `schemaVersion:"1.0"` 且 exit code 为 `0`。
- fixture matrix 覆盖 `tlp250.kicad_sym`、`4xxx`、`74xGxx`、`video_schlib_VCC.json.dsym`、`video_schlib_VCC.xml.dsym` 和 `MY-STM32/MY-STM32.kicad_sch`。
- 参数错误、解析/导出失败和 IO/path 错误仍分别保持 exit code `2`、`1`、`3`。

## Windows x64 smoke

Windows 证据必须在 Windows x64 主机上运行。详见 `docs/windows-cpp-release-smoke.md`。
标准入口是：

```powershell
.\scripts\windows-cpp-release-smoke.ps1 -FetchDeps
```

如果 Windows 主机已经预置并审计过生产依赖，可省略 `-FetchDeps`。
非 Windows 主机不得产生 pass 证据；只能显式运行 `-AllowSkip` 写入 skipped report。

通过条件：

- Release target 生成 `dist-cpp\kicad-symbol-toolkit-win-x64.exe`。
- `ctest --test-dir cpp/build-win -C Release --output-on-failure` 全部通过。
- smoke transcript 记录 help/version、fixture 成功路径和 exit code `1/2/3` 失败路径。
- `platform` 为 Windows x64；macOS/Linux 结果不能替代 Windows pass 证据。
- `.planning/validation/windows-cpp-smoke-report.json` 的 `status` 必须为 `pass`。

## DISA Symbols Corpus Audit

外部 DISA symbols 语料用于复核 JSON/XML DSYM、KiCad 和 GSch 之间的语义一致性。语料目录只读，不纳入仓库：

```bash
python3 scripts/disa-symbol-corpus-audit.py \
  --symbols-dir "/Users/renyuxiao/Documents/文稿/原理图资料/disa/video/symbols" \
  --report /tmp/disa-symbol-corpus-audit-report.json
```

通过条件：

- 112 对 `*.json.dsym` / `*.xml.dsym` 均可转 `symbol-ir-json`，完整 IR mismatch 为 0。
- DSYM -> KiCad/GSch -> IR 的可表达语义 mismatch 为 0。
- 完整 IR 差异只允许出现在 `pin.nameAt` / `pin.numberAt`，因为 KiCad/GSch 目标格式不承载 DISA pin 文本绝对位置。
- `BUSPCI-5V` / `video_schlib_BUSPCI-5V` 作为已知源数据差异记录，不计入转换失败。

## 证据路径

| Evidence | Source |
|----------|--------|
| Local C++ release gate | CMake configure/build/CTest transcript |
| Windows x64 smoke | Windows build + CTest + CLI smoke transcript |
| Windows runbook | `docs/windows-cpp-release-smoke.md` |
| PC integration contract | `docs/pc端使用指南.md` |
| PC stdout JSON schema | `cpp/contracts/pc-stdout.schema.json` |
| DISA symbols corpus audit | `scripts/disa-symbol-corpus-audit.py --report /tmp/disa-symbol-corpus-audit-report.json` |
| Dependency audit | `cpp/third_party/DEPENDENCIES.md` |

## Dependency Audit

当前签收结论：C++ 生产树已启用 `nlohmann/json v3.12.0` 和 `pugixml v1.15`；CLI11 未启用，GoogleTest 只作为可选测试依赖。默认 CMake configure 不联网拉取依赖，只有本机已安装生产依赖时才会直接通过；干净环境应使用 `cpp-fetch-deps` preset 或显式打开 `KICAD_INTEROP_CPP_FETCH_DEPS` 获取 pinned `FetchContent`。

发布前必须确认 `cpp/third_party/DEPENDENCIES.md` 与实际 CMake dependency target 一致，并把已启用生产依赖的 license 文本纳入发布包或 NOTICE。

## 签收条件

发布前必须同时满足：

- 本地 CMake/CTest release gate 通过。
- Windows x64 smoke pass 证据存在。
- PC 文档只把 `kicad-symbol-toolkit-win-x64.exe` 作为出货调用入口。
- stdout JSON 合同资产 `cpp/contracts/pc-stdout.schema.json` 与 CLI 实际输出保持一致。
- DISA symbols corpus audit 通过，且只把 `BUSPCI-5V` / `video_schlib_BUSPCI-5V` 记录为已知源数据差异。
- dependency audit 记录候选依赖版本、许可证、来源 URL 和启用状态。
- rollback 规则明确：失败时暂停发布原生 exe，修复 C++ CLI 后重新运行本地和 Windows 门禁。
