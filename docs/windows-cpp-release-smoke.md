# Windows C++ Release Smoke

本文档用于在 Windows x64 主机上验证原生 C++ CLI `kicad-symbol-toolkit-win-x64.exe` 可以启动、导入冻结 fixture、导出受支持格式，并保持 `1`、`2`、`3` 三类退出码边界。

## 目标产物

生产 smoke 只接受原生 C++ 可执行文件：

```text
dist-cpp\kicad-symbol-toolkit-win-x64.exe
```

Node SEA、Node sidecar、Web、API、WASM 或动态库路径不能作为 v3.0 生产 release evidence。

## Windows x64 构建

在 Windows x64 主机上执行：

```powershell
cmake -S cpp -B cpp/build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build cpp/build-win --config Release --target kicad-symbol-toolkit
New-Item -ItemType Directory -Force dist-cpp
Copy-Item cpp/build-win/Release/kicad-symbol-toolkit.exe dist-cpp/kicad-symbol-toolkit-win-x64.exe
```

如果 CMake generator 把 exe 放在不同配置目录，应只调整 `Copy-Item` 的源路径；目标文件名仍必须保持 `kicad-symbol-toolkit-win-x64.exe`，这样 PC 集成和 smoke 证据都能引用同一生产 artifact。

## 执行 smoke

先运行 CTest：

```powershell
ctest --test-dir cpp/build-win -C Release --output-on-failure
```

再对发布 exe 执行最小真实进程 smoke：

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
& $exe inspect --input BUSPCI.json.dfoo --input-format disa-json-dfoo
& $exe inspect --input BUSPCI.xml.dfoo --input-format disa-xml-dfoo
& $exe convert --input tlp250.kicad_sym --format symbol-ir-json
& $exe convert --input 4xxx --format kicad-symbol-lib
& $exe convert --input video_schlib_VCC.json.dsym --input-format disa-json-dsym --format kicad-symbol-lib
& $exe convert --input BUSPCI.json.dfoo --input-format disa-json-dfoo --format kicad-footprint --output BUSPCI.kicad_mod
& $exe convert --input BUSPCI.xml.dfoo --input-format disa-xml-dfoo --format footprint-ir-json
```

失败边界：

```powershell
& $exe convert --input MY-STM32\MY-STM32.kicad_sch --format symbol-ir-json; $LASTEXITCODE
& $exe convert --input tlp250.kicad_sym --format kicad-footprint --output should-not-exist.kicad_mod; $LASTEXITCODE
& $exe --bad-option; $LASTEXITCODE
& $exe inspect --input does-not-exist.kicad_sym; $LASTEXITCODE
```

通过条件：

- 成功命令 stdout 是 `schemaVersion:"1.0"` 的 JSON，且 `$LASTEXITCODE` 为 `0`。
- 四条失败边界覆盖 cross-kind/blocking、参数错误和 IO 错误；其中 cross-kind 请求返回 `1`，参数错误返回 `2`，IO 错误返回 `3`。
- stderr 只作为人工摘要，不用于结构化解析。
- smoke transcript 记录 commit、构建命令、Windows 版本、CPU 架构、exe 路径和关键命令结果。

## 证据归档

完成 Windows smoke 后，把以下信息交给 release 负责人审查：

- `dist-cpp\kicad-symbol-toolkit-win-x64.exe` 的构建来源和 commit。
- CMake configure/build/CTest transcript。
- 上述真实进程 smoke 命令、stdout JSON 摘要和 exit code。
- 如失败，附上失败命令参数数组、stderr 摘要和 stdout diagnostics。
