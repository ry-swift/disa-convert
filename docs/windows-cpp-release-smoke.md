# Windows C++ Release Smoke

本文档用于生成 Phase 30 的 REL-02 证据：在 Windows x64 主机上验证原生 C++ CLI `kicad-symbol-toolkit-win-x64.exe` 可以启动、导入冻结 fixture、导出受支持格式，并保持 `1`、`2`、`3` 三类退出码边界。

## 目标产物

生产 smoke 只接受原生 C++ 可执行文件：

```text
dist-cpp\kicad-symbol-toolkit-win-x64.exe
```

旧的 Node SEA、Web、API、WASM、Node sidecar 或 `dist-exe` 路径不能作为 v3.0 生产 release evidence。它们只能在 Phase 31 前作为历史实现或迁移期 oracle 参考。

## Windows x64 构建

在 Windows x64 主机上执行：

```powershell
cmake -S cpp -B cpp/build-win -G "Visual Studio 17 2022" -A x64
cmake --build cpp/build-win --config Release --target kicad-symbol-toolkit
New-Item -ItemType Directory -Force dist-cpp
Copy-Item cpp/build-win/cli/Release/kicad-symbol-toolkit.exe dist-cpp/kicad-symbol-toolkit-win-x64.exe
```

如果 CMake generator 把 exe 放在不同配置目录，应只调整 `Copy-Item` 的源路径；目标文件名仍必须保持 `kicad-symbol-toolkit-win-x64.exe`，这样 PC 集成和 smoke 报告都能引用同一生产 artifact。

## 执行 smoke

```powershell
pnpm run pc:cpp:win-smoke -- --require-windows --exe dist-cpp\kicad-symbol-toolkit-win-x64.exe
```

脚本会写出：

```text
.planning\validation\windows-cpp-smoke-report.json
```

报告只记录 stage、退出码、诊断摘要和输出文件存在性，不写入完整 artifact 内容。通过条件是 `status:"pass"`，且 `plannedStages` 覆盖：

- help/version
- `tlp250.kicad_sym`
- `4xxx`
- `74xGxx`
- `video_schlib_VCC.json.dsym`
- `video_schlib_VCC.xml.dsym`
- `MY-STM32/MY-STM32.kicad_sch`
- exit code `1`、`2`、`3`

## 非 Windows 开发机

macOS 或 Linux 只能验证脚本的 fail-closed 行为：

```bash
pnpm run pc:cpp:win-smoke
pnpm run pc:cpp:win-smoke -- --require-windows
```

第一条命令应写出 `status:"skipped"` 并退出 `0`；第二条命令应写出 `status:"fail"` 并退出 `1`。这只能证明非 Windows 主机不会伪造 REL-02，通过 REL-02 仍必须附上 Windows x64 主机运行的 `windows-cpp-smoke-report.json`。

## 证据归档

完成 Windows smoke 后，把以下信息交给 Phase 30 负责人审查：

- `dist-cpp\kicad-symbol-toolkit-win-x64.exe` 的构建来源和 commit。
- `.planning\validation\windows-cpp-smoke-report.json` 的 `status`、`platform`、`exePath`、`passedCount` 和 `stageCount`。
- 如失败，附上失败 stage 的 `diagnostics`、`stderr` 摘要和对应命令参数数组。
