# PC Integration Contract

本文档定义 PC 宿主程序集成 v3.0 KiCad Symbol Toolkit 的调用合同。v3.0 正式交付入口只有 Windows x64 原生 C++ 可执行文件：

```text
kicad-symbol-toolkit-win-x64.exe
```

TypeScript、Web、API、WASM、旧 Node 单 exe 或 sidecar 路径已经退出生产仓库，不作为 PC 产品出货调用入口或回滚目标。

## 调用方式

PC 宿主必须使用进程 API 传递 executable 和 argument array，不拼接 shell 字符串。这样可以避免路径空格、引号转义和输入文件名注入问题。

```text
executable: C:\Program Files\PcApp\tools\kicad-symbol-toolkit-win-x64.exe
arguments:
  inspect
  --input
  C:\work\project\tlp250.kicad_sym
  --max-bytes
  10485760
```

常用命令：

```text
kicad-symbol-toolkit-win-x64.exe inspect --input <path> --max-bytes 10485760
kicad-symbol-toolkit-win-x64.exe validate --input <path>
kicad-symbol-toolkit-win-x64.exe convert --input <path> --format <format> --filename <name> --output <path-or-dir>
```

## 支持格式

输入格式可自动识别，必要时用 `--input-format` 固定：

- `kicad-symbol-lib`
- `gsch-symbol-lib`
- `kicad-schematic`
- `kicad-footprint`
- `disa-json-dsym`
- `disa-xml-dsym`
- `disa-json-dfoo`
- `disa-xml-dfoo`

输出格式用 `--format` 指定：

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

footprint 是独立域：`kicad-footprint` 对应单个 KiCad `.kicad_mod` 文件，`disa-*-dfoo` 对应单个 DISA DFOO footprint 文件。CLI 不从 symbol library、schematic 或 `.kicad_pcb` 自动生成 footprint，也不把 `.pretty` footprint library 目录作为批量输入；PC 侧如需批量处理，应逐个 `.kicad_mod` 或 DFOO 文件调用。

## stdout JSON

stdout 只输出一段机器可解析 JSON，不写人类说明文字。PC 宿主应先解析 stdout，再根据 `ok` 和 `exitCode` 判断结果。

关键字段：

- `schemaVersion`: 当前固定为 `"1.0"`。
- `ok`: 命令是否成功。
- `exitCode`: 与进程退出码一致。
- `formatId`: 输入或主结果格式。
- `kind`: `symbol-library`、`schematic` 或 `footprint`。
- `metrics`: 统计信息，例如符号、实例、连接节点、footprint、pad、图元或 blocking diagnostics 数量；footprint 路径会填充 `footprintCount`、`footprintPadCount` 和 `footprintGraphicCount`。
- `diagnostics`: 结构化诊断列表，PC UI 可按 `severity`、`code`、`category` 展示。
- `document`: 轻量文档摘要或 IR 投影。
- `artifacts`: 未写文件时的内联 artifact 摘要。
- `outputFiles`: `--output` 写出的文件路径列表。

PC 端不得从 stderr 解析结构化结果。

## stderr

stderr 只用于人类可读摘要，例如 `ok`、`command failed`、参数错误或 IO 错误说明。stderr 是否为空不应作为唯一成功条件；以 stdout JSON 和进程 exit code 为准。

## exit code

- `0`: 成功，stdout JSON 的 `ok` 应为 `true`。
- `1`: 解析、校验、语义差异或导出失败。
- `2`: 参数错误，例如未知选项、缺少 `--format` 或格式不支持。
- `3`: IO、路径、文件不存在或 `--max-bytes` 大小限制失败。

PC 宿主应保留原始 exit code，用于日志、故障归类和自动回归。

## 输出路径

`--output` 可以是文件路径或目录路径：

- 指向文件时，CLI 写入该文件。
- 指向已存在目录时，CLI 根据 `--filename` 和目标格式生成文件名。
- 指向 DSYM 目录输出时，symbol library CLI 可写出多个 `.json.dsym` 或 `.xml.dsym` 文件。
- 指向 DFOO 或 KiCad footprint 输出时，CLI 写出单个 `.json.dfoo`、`.xml.dfoo` 或 `.kicad_mod` 文件。
- 未传 `--output` 时，CLI 可在 stdout JSON 的 `artifacts` 中返回轻量 artifact 摘要。

PC 宿主应优先把导出结果写到工作区临时目录，确认 stdout JSON `ok:true` 后再移动到最终位置。

## 资源限制

所有外部输入都按不可信数据处理。调用方应设置或接受默认 `--max-bytes`，并在 UI 层提示用户文件过大、路径不存在或权限不足。推荐从 `10485760` 字节开始，根据 PC 产品场景评估上限。

CLI 内部还会执行路径、大小、S-expression 深度/token、DISA 目录和 unsupported format guardrail。PC 宿主不应绕过这些限制。

## rollback

当本地 CMake/CTest release gate、Windows x64 smoke 或 PC 文档审查失败时：

- 暂停发布 `kicad-symbol-toolkit-win-x64.exe`。
- 保留上一版已签收的 C++ CLI artifact 作为回滚目标。
- 不要把旧 Node/Web/API/WASM 路径静默切回 PC 出货调用入口。
- 修复后重新运行 C++ release gate 和 Windows x64 smoke，再恢复发布流程。

## PC 验收清单

- 调用使用 executable + argument array。
- stdout JSON 能稳定解析，且 `schemaVersion` 为 `"1.0"`。
- stderr 只进入日志或人工提示。
- exit code `0/1/2/3` 均按合同处理。
- `--output` 文件和目录行为经过本地回归。
- `--max-bytes`、路径不存在、unsupported format 和 blocking diagnostics 都能在 UI 中清晰展示。
