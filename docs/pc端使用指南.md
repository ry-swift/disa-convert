# disa-converter PC 端使用指南

内部 C++ 开发者请先阅读 [C++ 项目图解](C++项目图解.md)，了解模块职责、数据流与源码阅读顺序。本页说明现有 CLI 的操作与进程调用合同。

`disa-converter` 是 C++20 命令行程序，只执行 XML DSYM→GSYM 和 XML DFOO→GFTP 两条前向转换。客户程序通过外部进程调用它；内部 core 不是进程内 SDK，也不承诺稳定 ABI。

## 1. 准备可执行文件

优先使用交付包中与目标系统和 CPU 架构匹配的程序：

- Windows：`bin\disa-converter.exe`
- UOS/银河麒麟：`bin/disa-converter`

解压后先查看版本：

```powershell
.\bin\disa-converter.exe --version
```

Linux 上只是可执行文件名和执行权限不同：

```bash
chmod +x ./bin/disa-converter
./bin/disa-converter --version
```

需从源码构建时，需要 CMake 3.24+ 和 C++20 编译器。以下命令使用已锁定的 `nlohmann_json 3.12.0` 和 `pugixml 1.15`：

```bash
cd cpp
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

本机已安装上述依赖时可省略 fetch 开关。单配置构建的程序位于 `cpp/build/disa-converter`（Windows 后缀为 `.exe`）；Windows 多配置生成器通常会放在 `cpp\build\<配置>\disa-converter.exe`。

## 2. 支持范围

| XML 输入 | `--input-format` | 输出 | `--format` |
| --- | --- | --- | --- |
| `.xml.dsym` / `.dsym` | `disa-xml-dsym` | `.gsym` | `gsch-symbol-lib` |
| `.xml.dfoo` / `.dfoo` | `disa-xml-dfoo` | `.gftp` | `gftp-footprint` |

`--input-format auto` 可通过上述后缀识别 XML 输入，`--format auto` 会选择对应的唯一输出格式。普通 `.xml` 文件和 stdin 没有可用后缀，必须显式传入 `--input-format disa-xml-dsym` 或 `disa-xml-dfoo`。

JSON、GSYM 和 GFTP 均不能作为输入。不支持反向 XML、原理图或其他格式路线。单个 DFOO 必须恰好可安全导出一个 Footprint，含多个 Footprint 时转换失败。

## 3. 调用示例

唯一业务命令是 `convert`；另有 `--help`/`-h` 和 `--version`。带有标准后缀的文件或只含一种 DISA 文件的目录会自动识别输入、输出格式，常规调用只需 `-i` 和 `-o`。路径必须作为独立参数传入并对含空格的路径加引号，不要拼接成 shell 命令字符串。

Windows 单文件 DSYM：

```powershell
.\bin\disa-converter.exe convert -i "C:\work\standard-symbol.dsym" -o "C:\work\standard-symbol.gsym"
```

Windows 单文件 DFOO：

```powershell
.\bin\disa-converter.exe convert -i "C:\work\standard-smd.dfoo" -o "C:\work\standard-smd.gftp"
```

Windows DSYM 目录会合并为一个 GSYM：

```powershell
.\bin\disa-converter.exe convert -i "C:\work\dsym-input" -o "C:\work\all-symbols.gsym"
```

DFOO 目录中每个源文件生成一个 GFTP。先创建输出目录，即使当前只有一个源文件也能明确进入目录写盘模式：

```powershell
New-Item -ItemType Directory -Force "C:\work\gftp-output" | Out-Null
.\bin\disa-converter.exe convert -i "C:\work\dfoo-input" -o "C:\work\gftp-output"
```

Linux 上的调用参数不变：

```bash
./bin/disa-converter convert -i "/data/standard-symbol.dsym" -o "/data/standard-symbol.gsym"
```

## 4. 参数与输入规则

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `--input` / `-i` | `-` | XML DSYM/DFOO 文件、目录或 stdin |
| `--output` / `-o` | 未指定 | 目标文件、目录或 `-` |
| `--input-format` | `auto` | `auto`、`disa-xml-dsym` 或 `disa-xml-dfoo` |
| `--format` / `-f` | `auto` | `auto`、`gsch-symbol-lib` 或 `gftp-footprint` |
| `--max-bytes` | `33554432` | CLI 读取上限，默认 32 MiB |

不传 `--input` 等价于 `--input -`，此时必须显式指定输入格式。`--max-bytes` 限制单文件或 stdin 的读取量；目录输入同时限制每个候选文件和所选文件总量。此外，每份 XML 的解析上限是 5 MiB。

目录输入按文件名稳定排序，并且：

- `auto` 下只有 DSYM 或只有 DFOO 时自动选择；两个家族同时存在时返回参数错误。
- 显式 `--input-format` 时只选择对应家族的后缀文件，其他普通文件（包括另一家族）不会被读取。
- DSYM 目录合并为一个 GSYM；DFOO 目录每个源文件生成一个 GFTP。

## 5. 文件写盘与 stdout artifact

输出模式由 `--output` 决定：

- 提供非 `-` 的 `--output` 时写盘。只有一个 artifact 且目标不是已存在目录时，直接写入该文件路径。
- 有多个 artifact，或目标已是目录时，创建/使用该目录，并按每个 `artifacts[].filename` 写入。
- 省略 `--output` 或传入 `--output -` 时不写文件；完整产物位于 stdout JSON 的 `artifacts[].content`，`outputFiles` 为空数组。
- 写盘成功后，`artifacts[].content` 为空字符串，实际路径列在 `outputFiles`。

解析、投影或导出出现 blocking 诊断时，转换在写盘前失败，批处理也不会发布部分 artifact。但 CLI 写盘是直接写入目标，不应视为所有 IO 失败下的原子发布保证；需要保护最终文件时，按第 7 节使用调用方的临时输出流程。

## 6. stdout 2.0 与成功判定

stdout 始终是唯一一个 `schemaVersion: "2.0"` JSON document，完整 schema 在交付包 `contracts/pc-stdout.schema.json`。不要将 stderr 合并到 stdout 后再解析 JSON。

| 进程退出码 | 含义 |
| --- | --- |
| `0` | 成功 |
| `1` | 解析、投影或导出失败 |
| `2` | 命令或参数错误 |
| `3` | IO、路径或 CLI 读取上限错误 |

调用方必须同时满足：

1. 进程退出码为 `0`。
2. stdout 只能完整解析为一个 JSON document，其 `schemaVersion` 为 `"2.0"`。
3. JSON 中 `ok=true` 且 `exitCode=0`，并且 `exitCode` 与进程退出码一致。
4. 写盘模式下，`outputFiles` 中的每个目标都存在且非空；stdout artifact 模式下，则校验 `artifacts[].content` 非空。

成功表示完成既有兼容转换，不承诺逐字段无损。`diagnostics` 同时提供 warning 和 blocking 诊断：warning 说明默认处理、近似或未映射内容，调用方应展示或留存；blocking 阻止转换。不要仅通过 stderr 文本判定结果。

## 7. 调用方的进程处理流程

客户程序调用外置 CLI 时，按以下顺序处理。当前仓库没有附带独立 Java 示例文件：

1. 检查 CLI、输入的绝对路径和执行权限，准备最终输出同一父目录下的临时输出位置。
2. 用参数数组启动进程，将临时位置作为 `--output`；不拼接 shell 字符串。
3. 并发读取 stdout 和 stderr，不合并两个流；设置超时和捕获上限，超限后终止并回收进程。
4. 按第 6 节校验唯一 JSON、版本、退出码和产物。进程崩溃、输出截断或 JSON 无效均按失败处理。
5. 校验成功后才将临时产物发布到最终路径，优先使用文件系统支持的原子替换；不支持时，由调用方明确替换失败的恢复策略。
6. 在成功或失败路径上均清理本次创建的临时文件。

目录批处理先创建独立临时输出目录，逐一校验 `outputFiles` 中的所有文件再发布；多个文件逐个移动不等于整批原子发布。

## 8. 目标机验证边界

开发机上的构建、CTest、schema 和转换验收只证明通用合同，不能替代目标机 release 证据。正式发布前必须在对应的真实 Windows 10/11、UOS V20 桌面版或银河麒麟 V10 桌面版主机上运行仓库提供的 release smoke，并确认操作系统、CPU 架构和解压后交付包均匹配。

## 2026-09-21 标准覆盖与兼容变化

依据 DISA 4001.11、4001.22、4001.23—2025 建立字段和枚举基线。支持范围、逐字段清单及复现方法见 [标准覆盖清单](C++项目图解.md#9-disa-2025-标准覆盖基线)。标准检查保留历史兼容处理；非法 XML、非有限数值、断链、重复 ID、未知对象和输出安全检查仍生效。

本次不改变 CLI 参数、stdout 2.0 和退出码。以 `da1110d` 为兼容基线，恢复 Depth、Purpose、公差、字体、颜色及空 Purpose 等历史处理；区域仅保留轮廓，矩形孔沿用半尺寸槽孔近似，历史焊盘类型按孔和层推导，均有 warning。零尺寸仅兼容锡膏占位，铜焊盘和钻孔仍须正尺寸。组合焊盘、热焊/隔离、多孔等仍失败。原始 14 个 DSYM、BUSPCI 及 video 递归目录作为成功回归样本，源文件保持不变。

上面的成功示例使用仓库 `cpp/tests/fixtures/standard-symbol.dsym` 和 `standard-smd.dfoo`，请先复制到示例目录。生成文本已做自动验证；目标编辑器实际导入仍需验证。
