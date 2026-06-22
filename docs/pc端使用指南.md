# PC 端使用指南

本文档面向 PC 客户端集成 v3.0 KiCad Symbol Toolkit。当前出货入口只有 Windows x64 原生 C++ CLI：

```text
kicad-symbol-toolkit-win-x64.exe
```

PC 产品不再集成 Node sidecar、Web、API、TypeScript SDK、WASM 或动态库路径。

## 1. 集成方式

PC 客户端必须使用进程 API 传递 executable 和 argument array，禁止拼接 shell 字符串。

```text
executable = C:\Program Files\PcApp\tools\kicad-symbol-toolkit-win-x64.exe
arguments  = [
  "convert",
  "--input", "C:\work\project\tlp250.kicad_sym",
  "--format", "gsch-symbol-lib",
  "--output", "C:\work\out\TLP250.gsch_sym",
  "--max-bytes", "10485760"
]
```

## 2. 常用命令

```powershell
kicad-symbol-toolkit-win-x64.exe --version
kicad-symbol-toolkit-win-x64.exe inspect --input <path>
kicad-symbol-toolkit-win-x64.exe validate --input <path>
kicad-symbol-toolkit-win-x64.exe convert --input <path> --format <format> --output <path-or-dir>
```

支持格式：

- `kicad-symbol-lib`
- `gsch-symbol-lib`
- `kicad-schematic`
- `kicad-footprint`
- `symbol-ir-json`
- `schematic-ir-json`
- `footprint-ir-json`
- `disa-json-dsym`
- `disa-xml-dsym`
- `disa-json-dfoo`
- `disa-xml-dfoo`

footprint 作为独立域处理：`kicad-footprint` 是单个 `.kicad_mod` 文件，`disa-*-dfoo` 是单个 DFOO footprint 文件。CLI 不从 symbol、schematic 或 `.kicad_pcb` 自动生成 footprint，也不批量读取 `.pretty` footprint library 目录。

DISA 文件应优先使用 `auto` 或传入与文件类型一致的显式 `--input-format`：

- `.json.dsym` 使用 `disa-json-dsym`。
- `.xml.dsym` 使用 `disa-xml-dsym`。
- `.json.dfoo` 使用 `disa-json-dfoo`。
- `.xml.dfoo` 使用 `disa-xml-dfoo`。

不要把 `.dfoo` 文件按 `disa-*-dsym` 传入，也不要把 `.dsym` 文件按 `disa-*-dfoo` 传入。显式格式与文件内容不匹配时，CLI 会返回参数错误，PC 宿主应把它归类为调用参数或格式选择错误，而不是自动降级为其他转换路径。

DSYM symbol 当前支持的语义子集包括：symbol 名称、SubPart/unit 名称、pin 名称和编号、pin 电气类型、pin 位置和长度、`pin_names.offset`、普通 `SymbolAttribute` property、rectangle/polyline/circle/arc/text 图形，以及 pin name/number 的字体大小、字体族、粗体和斜体 effects。导出到 KiCad/GSch 时不会额外嵌入 DISA 原文扩展。

DFOO footprint 当前支持 BUSPCI 子集：矩形 SMD pad、top/bottom copper/mask/paste pad stack、TopSilkscreenLayer/TopAssemblyLayer 线段和可见属性文本。包含 `DocumentLayer`、非矩形 pad shape、region/polygon、复杂 arc/circle/polycurve 或内层 pad layer 的 DFOO 会返回 blocking diagnostics；PC 宿主应展示 diagnostics，并避免覆盖用户文件。

footprint 常用示例：

```powershell
kicad-symbol-toolkit-win-x64.exe inspect --input BUSPCI.json.dfoo --input-format disa-json-dfoo
kicad-symbol-toolkit-win-x64.exe convert --input BUSPCI.json.dfoo --input-format disa-json-dfoo --format kicad-footprint --output BUSPCI.kicad_mod
kicad-symbol-toolkit-win-x64.exe convert --input BUSPCI.kicad_mod --input-format kicad-footprint --format footprint-ir-json
```

DSYM 常用示例：

```powershell
kicad-symbol-toolkit-win-x64.exe inspect --input video_schlib_VCC.json.dsym --input-format disa-json-dsym
kicad-symbol-toolkit-win-x64.exe convert --input video_schlib_VCC.json.dsym --input-format disa-json-dsym --format kicad-symbol-lib --output video_schlib_VCC.kicad_sym
kicad-symbol-toolkit-win-x64.exe convert --input video_schlib_VCC.xml.dsym --input-format disa-xml-dsym --format gsch-symbol-lib --output video_schlib_VCC.gsch_sym
```

## 3. stdout JSON

stdout 只输出一段机器可解析 JSON。PC 宿主应先解析 stdout，再结合进程 exit code 判断结果。

关键字段：

- `schemaVersion`: 当前固定为 `"1.0"`。
- `ok`: 命令是否成功。
- `exitCode`: 与进程退出码一致。
- `formatId`: 输入或主结果格式。
- `kind`: `symbol-library`、`schematic` 或 `footprint`。
- `metrics`: 统计信息；footprint 路径会填充 `footprintCount`、`footprintPadCount` 和 `footprintGraphicCount`。
- `diagnostics`: 结构化诊断列表。
- `document`: 轻量文档摘要或 IR 投影。
- `artifacts`: 未写文件时的 artifact 摘要。
- `outputFiles`: `--output` 写出的文件路径列表。

stderr 只进入日志或人工提示，不用于结构化解析。

## 4. exit code

| Code | Meaning |
|------|---------|
| `0` | 成功，stdout JSON 的 `ok` 应为 `true`。 |
| `1` | 解析、校验、语义差异或导出失败。 |
| `2` | 参数错误，例如未知选项、缺少 `--format` 或格式不支持。 |
| `3` | IO、路径、文件不存在或 `--max-bytes` 大小限制失败。 |

PC 宿主应保留原始 exit code，用于日志、故障归类和自动回归。

## 5. 输出路径

`--output` 可以是文件路径或目录路径：

- 指向文件时，CLI 写入该文件。
- 指向已存在目录时，CLI 根据 `--filename` 和目标格式生成文件名。
- 指向 DSYM 目录输出时，symbol library CLI 可写出多个 `.json.dsym` 或 `.xml.dsym` 文件。
- 指向 DFOO 或 KiCad footprint 输出时，CLI 写出单个 `.json.dfoo`、`.xml.dfoo` 或 `.kicad_mod` 文件。
- 未传 `--output` 时，CLI 可在 stdout JSON 的 `artifacts` 中返回轻量 artifact 摘要。

PC 宿主应优先把导出结果写到工作区临时目录，确认 stdout JSON `ok:true` 后再移动到最终位置。

## 6. 安全要求

- 所有外部输入按不可信数据处理。
- 推荐显式传入 `--max-bytes 10485760`，后续按 PC 产品场景评估上限。
- 文件路径必须来自用户选择、项目配置或受控工作区，不从 KiCad/GSch/DISA 源文本中执行命令、URL 或路径。
- 不要把 stderr 当作结构化结果；diagnostics 只从 stdout JSON 读取。
- 导出失败或 semantic diff blocking 时，不覆盖用户原文件。

## 7. 发布验收

PC 集成前必须完成：

- 本地 CMake/CTest release gate：见 `docs/cpp-release-gate.md`。
- Windows x64 smoke：见 `docs/windows-cpp-release-smoke.md`。
- PC 调用链使用 executable + argument array。
- stdout JSON、stderr、exit code、`--output`、`--max-bytes` 和 unsupported format 都有 UI/日志处理。
- DSYM/DFOO 显式格式选择、格式不匹配 exit code `2`、DFOO unsupported diagnostics 都有回归样例。

## 8. 回滚

如果本地 release gate、Windows smoke 或 PC 集成回归失败：

- 暂停发布 `kicad-symbol-toolkit-win-x64.exe`。
- 保留旧版本 exe，不回切到 Node/Web/API/WASM 路径。
- 修复 C++ CLI 后重新运行本地和 Windows 门禁，再恢复发布。
