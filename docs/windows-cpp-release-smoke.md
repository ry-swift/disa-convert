# Windows C++ Release Smoke

本文档用于在 Windows x64 主机上验证原生 C++ CLI `kicad-symbol-toolkit-win-x64.exe` 可以启动、导入冻结 fixture、导出受支持格式，并保持 `1`、`2`、`3` 三类退出码边界。

## 目标产物

生产 smoke 只接受原生 C++ 可执行文件：

```text
dist-cpp\kicad-symbol-toolkit-win-x64.exe
```

Node SEA、Node sidecar、Web、API、WASM 或动态库路径不能作为 v3.0 生产 release evidence。

## Windows x64 构建

推荐使用仓库脚本执行完整 smoke。干净 Windows 主机可显式拉取 pinned 依赖：

```powershell
.\scripts\windows-cpp-release-smoke.ps1 -FetchDeps
```

已预置 `nlohmann_json 3.12.0` 和 `pugixml 1.15` 的 Windows 主机可省略 `-FetchDeps`。脚本默认使用
`Visual Studio 17 2022`、`x64`、`cpp/build-win` 和 `dist-cpp\kicad-symbol-toolkit-win-x64.exe`。
如需只验证已有 exe，可传入 `-SkipBuild -ExePath <path>`。

## 执行 smoke

脚本会按顺序执行：

```powershell
cmake -S cpp -B cpp/build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build cpp/build-win --config Release --target kicad-symbol-toolkit
Copy-Item cpp/build-win/Release/kicad-symbol-toolkit.exe dist-cpp/kicad-symbol-toolkit-win-x64.exe
ctest --test-dir cpp/build-win -C Release --output-on-failure
```

并对发布 exe 执行最小真实进程 smoke：

```powershell
$exe = "dist-cpp\kicad-symbol-toolkit-win-x64.exe"
& $exe --version
& $exe --help
& $exe inspect --input tlp250.kicad_sym
& $exe inspect --input 4xxx
& $exe inspect --input 74xGxx
& $exe inspect --input video_schlib_VCC.json.dsym --input-format disa-json-dsym
& $exe inspect --input video_schlib_VCC.xml.dsym --input-format disa-xml-dsym
& $exe inspect --input MY-STM32\MY-STM32.kicad_sch
& $exe convert --input tlp250.kicad_sym --format symbol-ir-json
& $exe convert --input 4xxx --format kicad-symbol-lib
& $exe convert --input video_schlib_VCC.json.dsym --input-format disa-json-dsym --format kicad-symbol-lib
```

失败边界：

```powershell
& $exe convert --input MY-STM32\MY-STM32.kicad_sch --format symbol-ir-json; $LASTEXITCODE
& $exe --bad-option; $LASTEXITCODE
& $exe inspect --input does-not-exist.kicad_sym; $LASTEXITCODE
```

通过条件：

- 成功命令 stdout 是 `schemaVersion:"1.0"` 的 JSON，且 `$LASTEXITCODE` 为 `0`。
- 三条失败边界覆盖 unsupported export、参数错误和 IO 错误；其中 unsupported export 返回 `1`，参数错误返回 `2`，IO 错误返回 `3`。
- stderr 只作为人工摘要，不用于结构化解析。
- `.planning\validation\windows-cpp-smoke-report.json` 记录 Windows 版本、CPU 架构、exe 路径、关键命令 stdout JSON 摘要和 exit code，且 `status` 为 `pass`。

非 Windows 主机只能运行：

```powershell
pwsh ./scripts/windows-cpp-release-smoke.ps1 -AllowSkip
```

这只会写入 `status:"skipped"`，不能作为 Windows release pass 证据。

## 证据归档

完成 Windows smoke 后，把以下信息交给 release 负责人审查：

- `dist-cpp\kicad-symbol-toolkit-win-x64.exe` 的构建来源和 commit。
- CMake configure/build/CTest transcript。
- `.planning\validation\windows-cpp-smoke-report.json`。
- 如失败，附上失败命令参数数组、stderr 摘要和 stdout diagnostics。
