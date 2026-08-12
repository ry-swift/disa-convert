# PC 端使用指南

本文档面向在客户自有 Java 8+ JAR 中集成 v3.0 KiCad Symbol Toolkit 的团队。本仓库只交付六个平台原生 C++ CLI，不提供 Java JAR、Maven 坐标、JNI/JNA、Node sidecar、Web/API、TypeScript SDK、WASM 或动态库。

| 平台 | 固定归档名 | CLI 文件 |
| --- | --- | --- |
| Windows x86_64 | `kicad-symbol-toolkit-0.1.0-windows-x86_64.zip` | `bin/kicad-symbol-toolkit.exe` |
| Windows ARM64 | `kicad-symbol-toolkit-0.1.0-windows-arm64.zip` | `bin/kicad-symbol-toolkit.exe` |
| UOS V20 桌面版 x86_64 | `kicad-symbol-toolkit-0.1.0-uos-v20-x86_64.tar.gz` | `bin/kicad-symbol-toolkit` |
| UOS V20 桌面版 ARM64 | `kicad-symbol-toolkit-0.1.0-uos-v20-arm64.tar.gz` | `bin/kicad-symbol-toolkit` |
| 银河麒麟 V10 桌面版 x86_64 | `kicad-symbol-toolkit-0.1.0-kylin-v10-x86_64.tar.gz` | `bin/kicad-symbol-toolkit` |
| 银河麒麟 V10 桌面版 ARM64 | `kicad-symbol-toolkit-0.1.0-kylin-v10-arm64.tar.gz` | `bin/kicad-symbol-toolkit` |

每个归档必须逐字包含下列相对路径，不能把 CLI 或文档移动到其他层级：

```text
bin/kicad-symbol-toolkit(.exe)
contracts/pc-stdout.schema.json
docs/客户接入指南.md
docs/ProcessBuilderExample.java
THIRD-PARTY-NOTICES.txt
SHA256SUMS
```

`SHA256SUMS` 必须覆盖除自身外的全部五个文件；归档旁另有同名 `.sha256` sidecar。部署前先核对 sidecar，再按精确相对路径核对包内清单与校验和；Linux 解包后若执行位丢失，执行 `chmod +x bin/kicad-symbol-toolkit`。

## 1. 集成方式

PC 客户端必须使用进程 API 传递外置 CLI 的绝对路径和 argument array，禁止拼接 shell 字符串。路径按 UTF-8 处理；包含空格的路径仍只占一个数组元素，不能自行加引号或转义为命令行文本。

```text
executable = C:\Program Files\Pc App\tools\kicad-symbol-toolkit.exe
arguments  = [
  "convert",
  "--input", "C:\work\项目 A\tlp250.kicad_sym",
  "--format", "gsch-symbol-lib",
  "--output", "C:\work\输出目录\TLP250.gsym",
  "--max-bytes", "10485760"
]
```

Java 参考实现同时位于仓库 `examples/customer-java/ProcessBuilderExample.java` 和归档 `docs/ProcessBuilderExample.java`，只使用 Java 8 标准库，演示：

- `ProcessBuilder(List<String>)` 参数数组，不经过 shell。
- stdout/stderr 两条线程并行排空，stdout 按 UTF-8 解析，stderr 单独写日志。
- stdout 先完成严格单 JSON document 语法解析，再按类型提取 `schemaVersion`、`ok`、`exitCode` 和 version `document.os`/`arch`，不使用字符串包含判断冒充解析。
- 启动后立即关闭 stdin，并对进程、输出捕获设置边界。
- 30 秒超时后先正常终止，再强制终止；客户应按文件规模保留可配置超时。
- 启动时调用 `--version`，核对 `schemaVersion`、进程/JSON exit code、`document.os` 和 `document.arch`。
- CLI 先写同目录临时文件，只有 `ok:true`、exit code `0` 且临时文件非空时才原子发布到最终路径。

CLI 是阻塞进程，桌面 UI 必须在客户自己的工作线程或任务池调用；同一输出路径不得并发写入。不同输入/输出路径可以并发启动独立 CLI，但线程数和总输入大小必须由客户产品限流。

### 1.1 编译并运行 Java 8 示例

解压归档后，在归档根目录打开 PowerShell。JDK 8 使用下面的命令：

```powershell
New-Item -ItemType Directory -Force java-classes | Out-Null
javac -encoding UTF-8 -source 8 -target 8 -d java-classes docs\ProcessBuilderExample.java
java -cp java-classes ProcessBuilderExample `
  (Resolve-Path bin\kicad-symbol-toolkit.exe) `
  (Resolve-Path C:\work\input\tlp250.kicad_sym) `
  C:\work\output\tlp250.symbol-ir.json
```

JDK 9 及以上把 `javac` 一行替换为：

```powershell
javac -encoding UTF-8 --release 8 -d java-classes docs\ProcessBuilderExample.java
```

三个运行参数必须依次为 CLI 绝对路径、输入文件绝对路径、输出文件绝对路径。输出目录必须预先存在；示例固定演示 `auto -> symbol-ir-json`，生产 JAR 可按同样的参数数组方式选择本指南第 2 节列出的其他命令和格式。

成功时 Java 输出 `published: <输出路径>`。失败时不要只看 Java 异常文字，应同时保存进程退出码、stdout 原始 JSON 和带 `[kicad-toolkit stderr]` 前缀的 stderr。若启动自检报告 `document.os` 或 `document.arch` 与宿主不一致，说明部署了错误平台/架构的程序，必须停止调用并更换归档。

### 1.2 集成到客户 JAR

生产代码直接复用示例中的四段逻辑即可：

1. 启动时执行一次 `--version`，校验 `schemaVersion`、`document.os` 和 `document.arch`。
2. 每次调用使用 `ProcessBuilder(List<String>)`，第一个元素为外置 CLI 绝对路径，其余元素逐项传参，禁止经过 `cmd.exe /c` 或拼接命令字符串。
3. 并发排空 stdout/stderr，等待 EOF 后把 stdout 解析为唯一 JSON document，并要求进程退出码等于 JSON `exitCode`。
4. 导出到最终文件同目录的临时文件；仅在 exit code `0`、`ok:true` 且临时文件非空时原子移动到最终路径。

客户 JAR 不应把 EXE 嵌入 classpath 后直接执行。安装程序应把匹配系统与架构的 CLI 部署为独立文件，JAR 通过配置或安装目录解析其绝对路径。升级时同时替换 CLI、schema 和本文档，并保留上一版归档用于回滚。

### 1.3 Java 常见错误

| 现象 | 处理 |
| --- | --- |
| `CreateProcess error=2` | CLI 路径错误或文件未部署；打印脱敏后的绝对路径并检查文件存在。 |
| Windows 提示无法运行此应用 | EXE 架构与系统不匹配，核对 `x86_64` / `arm64`。 |
| 超时后仍占用输出文件 | 确保只操作临时输出；终止直接子进程后等待 stdout/stderr 读取线程结束。 |
| stdout 无法解析 | 按协议错误处理并保留原文；禁止从 stderr 或 stdout 尾部猜测结果。 |
| exit code 与 JSON `exitCode` 不同 | 按协议不一致失败处理，不发布输出。 |
| 路径含中文或空格失败 | 每个路径只作为一个参数元素传入，不手工加引号。 |

## 2. 常用命令

```powershell
kicad-symbol-toolkit.exe --version
kicad-symbol-toolkit.exe inspect --input <path>
kicad-symbol-toolkit.exe validate --input <path>
kicad-symbol-toolkit.exe convert --input <path> --format <format> --output <path-or-dir>
```

PC 合同输入格式：

- `auto`
- `kicad-symbol-lib`
- `gsch-symbol-lib`
- `kicad-schematic`
- `disa-json-dsym`
- `disa-xml-dsym`
- `disa-json-dfoo`
- `disa-xml-dfoo`

PC 合同输出格式：

- `auto`
- `kicad-symbol-lib`
- `gsch-symbol-lib`
- `kicad-schematic`
- `symbol-ir-json`
- `schematic-ir-json`
- `disa-json-dsym`
- `disa-xml-dsym`
- `gftp-footprint`

`--format auto` 只基于 CLI 已经识别出的输入格式做输出选择，不会引入额外的文件扩展名判断，也不改变 `--input-format auto` 的输入识别语义。混合输出如 `--format auto,symbol-ir-json` 会保留顺序，只把其中的 `auto` 替换成实际输出格式。

| 已识别输入格式 | `--format auto` 实际输出 |
| --- | --- |
| `kicad-symbol-lib` | `kicad-symbol-lib` |
| `gsch-symbol-lib` | `gsch-symbol-lib` |
| `kicad-schematic` | `kicad-schematic` |
| `disa-json-dsym` | `gsch-symbol-lib` |
| `disa-xml-dsym` | `gsch-symbol-lib` |
| `disa-json-dfoo` | `gftp-footprint` |
| `disa-xml-dfoo` | `gftp-footprint` |

DSYM symbol 输入按 PC 合同自动导出为 GSYM：`.json.dsym` / `.xml.dsym` 搭配 `--format auto` 时写出 `gsch-symbol-lib` / `.gsym`，不会自动回写原 DSYM。显式指定 `--format disa-json-dsym` 或 `--format disa-xml-dsym` 时，原有 DSYM 输出行为不变。

DFOO footprint 输入按 PC 合同只自动导出为 GFTP footprint：`.json.dfoo` / `.xml.dfoo` 可搭配 `--format auto` 或显式 `--format gftp-footprint` 写出 `.gftp`，不会自动回写 `.json.dfoo` / `.xml.dfoo`。`gsch-symbol-lib` 只用于 symbol/DSYM，不是 DFOO 的别名；如果把 DFOO 输入错误地配成 `gsch-symbol-lib`，CLI 会按 unsupported footprint export 返回失败。`.kicad_mod`、`.pretty` footprint library 和 `footprint-ir-json` 仍是 C++ 内部能力，不属于 PC 公共支持格式。

DISA 文件应优先使用 `auto` 或传入与文件类型一致的显式 `--input-format`：

- `.json.dsym` 使用 `disa-json-dsym`。
- `.xml.dsym` 使用 `disa-xml-dsym`。
- `.json.dfoo` 使用 `disa-json-dfoo`。
- `.xml.dfoo` 使用 `disa-xml-dfoo`。

不要把 DSYM 和 DFOO 的显式格式混用。显式格式与文件内容不匹配时，CLI 会返回参数错误，PC 宿主应把它归类为调用参数或格式选择错误，而不是自动降级为其他转换路径。

DSYM symbol 当前支持的语义子集包括：symbol 名称、SubPart/unit 名称、pin 名称和编号、pin 电气类型、pin 位置和长度、`pin_names.offset`、普通 `SymbolAttribute` property、rectangle/polyline/circle/arc/text 图形，以及 pin name/number 的位置、字体大小、字体族、粗体和斜体 effects。导出到 KiCad/GSch 时不会额外嵌入 DISA 原文扩展。

`disa-json-dsym` / `disa-xml-dsym` 转 `kicad-symbol-lib` / `gsch-symbol-lib` 的一致性承诺是“目标格式可表达子集语义一致”，不是完整 DISA 原文保真。KiCad/GSch 目标输出当前不承载 DISA property 隐藏标记；纯 GSch 当前也不承载 DISA `Symbol` 上的 `IsHomogeneous`、`Purpose`、`Tolerance`，以及 pin name/number 的 DISA `Text2D` 绝对位置。需要完整保真时，应使用 `symbol-ir-json` 或继续保留源 DSYM。

DSYM 输出采用原样优先策略：源 `.json.dsym` / `.xml.dsym` 中不存在的 `IsHomogeneous`、`Purpose`、`Tolerance` 等 Symbol 字段不会在 DSYM 重新输出时被工具凭空合成。为保证 KiCad/GSch 可读性，转换到 `kicad-symbol-lib` 或 `gsch-symbol-lib` 时仍会在内部补齐 KiCad 必需的 `Reference`、`Value`、`Footprint`、`Datasheet` property；这些合成 property 不会反写回 DSYM 输出。

DSYM 常用示例：

```powershell
kicad-symbol-toolkit.exe inspect --input video_schlib_VCC.json.dsym --input-format disa-json-dsym
kicad-symbol-toolkit.exe convert --input video_schlib_VCC.json.dsym --input-format disa-json-dsym --format kicad-symbol-lib --output video_schlib_VCC.kicad_sym
kicad-symbol-toolkit.exe convert --input video_schlib_VCC.xml.dsym --input-format auto --format auto --output video_schlib_VCC.gsym
kicad-symbol-toolkit.exe convert --input video_schlib_VCC.xml.dsym --input-format disa-xml-dsym --format gsch-symbol-lib --output video_schlib_VCC.gsym
```

DFOO 常用示例：

```powershell
kicad-symbol-toolkit.exe inspect --input BUSPCI.json.dfoo --input-format disa-json-dfoo
kicad-symbol-toolkit.exe convert --input BUSPCI.xml.dfoo --input-format disa-xml-dfoo --format auto --output BUSPCI.gftp
```

## 3. stdout JSON

stdout 必须恰好输出一个完整 JSON document，不能混入 banner、进度或多余行。PC 宿主应完整读取到 EOF 后解析，再结合进程 exit code 判断结果；不能按行截取“最后一段 JSON”。

关键字段：

- `schemaVersion`: 当前固定为 `"1.0"`。
- `ok`: 命令是否成功。
- `exitCode`: 与进程退出码一致。
- `formatId`: 输入或主结果格式。
- `kind`: `symbol-library`、`schematic` 或 `footprint`。
- `metrics`: 统计信息。
- `diagnostics`: 结构化诊断列表。
- `document`: 轻量文档摘要或 IR 投影；`--version` 时还包含规范化 `os` 和 `arch`。
- `artifacts`: 未写文件时的 artifact 摘要。
- `outputFiles`: `--output` 写出的文件路径列表。

stderr 只进入日志或人工提示，不用于结构化解析。为避免管道缓冲区互锁，客户必须与 stdout 并发读取；等待进程退出后才读取其中一条流可能死锁。

## 4. exit code

| Code | Meaning |
|------|---------|
| `0` | 成功，stdout JSON 的 `ok` 应为 `true`。 |
| `1` | 解析、校验、语义差异或导出失败。 |
| `2` | 参数错误，例如未知选项、缺少 `--format` 或格式不支持。 |
| `3` | IO、路径、文件不存在或 `--max-bytes` 大小限制失败。 |

PC 宿主应保留原始 exit code，用于日志、故障归类和自动回归。

故障单至少保留以下模板；路径、客户数据和凭据按产品脱敏规则处理：

```text
平台/架构与归档 SHA-256:
CLI --version stdout:
参数数组（脱敏后）:
开始时间/耗时/是否超时:
进程 exit code:
stdout 原始 JSON:
stderr 原始文本:
输入格式/文件大小:
临时输出与最终输出状态:
```

## 5. 输出路径

`--output` 可以是文件路径或目录路径：

- 指向文件时，CLI 写入该文件。
- 指向已存在目录时，CLI 根据 `--filename` 和目标格式生成文件名。
- 指向 DSYM 目录输出时，symbol library CLI 可写出多个 `.json.dsym` 或 `.xml.dsym` 文件。
- 未传 `--output` 时，CLI 可在 stdout JSON 的 `artifacts` 中返回轻量 artifact 摘要。

PC 宿主应优先把导出结果写到工作区临时目录，确认 stdout JSON `ok:true` 后再移动到最终位置。

## 6. 安全要求

- 所有外部输入按不可信数据处理。
- 推荐显式传入 `--max-bytes 10485760`，后续按 PC 产品场景评估上限。
- 文件路径必须来自用户选择、项目配置或受控工作区，不从 KiCad/GSch/DISA 源文本中执行命令、URL 或路径。
- 不要把 stderr 当作结构化结果；diagnostics 只从 stdout JSON 读取。
- 导出失败或 semantic diff blocking 时，不覆盖用户原文件。
- Java 8 的 `destroy()` / `destroyForcibly()` 只保证终止直接子进程。当前原生 CLI 不派生子进程；若客户以后在外层增加会派生进程的包装器，Windows 必须用 Job Object 或等价进程树监督机制，不能把单进程终止当成整棵进程树终止。

## 7. 发布验收

PC 集成前必须完成：

- 本地开发 gate：
  - `cmake --fresh -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DKICAD_INTEROP_CPP_FETCH_DEPS=ON`
  - `cmake --build cpp/build`
  - `ctest --test-dir cpp/build --output-on-failure`
- Windows x86_64：在真实 Windows x64 主机运行 `.\scripts\windows-cpp-release-smoke.ps1 -Arch x64 -FetchDeps`；只接受 Windows 10/11 客户端，拒绝 Server。
- Windows ARM64：在真实 Windows ARM64 主机运行 `.\scripts\windows-cpp-release-smoke.ps1 -Arch ARM64 -FetchDeps`；只接受 Windows 11 客户端，拒绝 Server。
- UOS V20 桌面版 x86_64/ARM64：分别在对应真实目标机运行 `scripts/linux-cpp-release-smoke.sh uos-v20 --fetch-deps`。
- 银河麒麟 V10 桌面版 x86_64/ARM64：分别在对应真实目标机运行 `scripts/linux-cpp-release-smoke.sh kylin-v10 --fetch-deps`。
- Windows x86_64 与 UOS V20 x86_64 发布主机必须在 `PATH` 中提供同架构 JDK 8+ 的 `java` / `javac`。这两台主机分别以 Java 8 目标编译归档内 `docs/ProcessBuilderExample.java`，并通过它真实调用解包后的 CLI；其他四个目标不重复该跨语言 smoke。
- 每个目标的 pass report 必须证明干净 Release build、完整 CTest、version、inspect、validate、DSYM→GSYM、DFOO→GFTP、退出码 1/2/3、中文与空格路径、`--max-bytes` exit 3、失败不覆盖既有输出、架构与依赖审计、精确包内相对路径/全文件 SHA-256 和从 `bin/` 解包复跑全部通过；Windows report 还必须记录客户端版本、build、caption、ProductType 与宿主架构。
- Windows x86_64 与 UOS V20 x86_64 的 pass report 还必须包含 `javaProcessBuilderGate.status: "pass"` 和实际 `javac` 版本；其他四个平台必须记录 `status: "not-required"`，不能用它们替代上述 Windows/Linux Java 调用证据。
- 任何交叉编译、模拟器、容器、改名文件或 macOS 开发机结果都不能替代上述真实目标机证据；未执行的平台保持 pending。
- DISA symbols corpus audit：
  - `python3 scripts/disa-symbol-corpus-audit.py --tool cpp/build/kicad-symbol-toolkit`
  - 112 对 `*.json.dsym` / `*.xml.dsym` 应配对完整、JSON/XML 完整 IR mismatch 为 `0`、KiCad/GSch 可表达语义 mismatch 为 `0`。
- stdout JSON 合同资产：见 `cpp/contracts/pc-stdout.schema.json`。
- PC 调用链使用 executable + argument array。
- stdout JSON、stderr、exit code、`--output`、`--max-bytes` 和 unsupported format 都有 UI/日志处理。
- DSYM 显式格式选择和格式不匹配 exit code `2` 都有回归样例。
- DFOO 显式格式选择、`gftp-footprint` 输出和错误输出格式失败都有回归样例。

## 8. 回滚

如果本地 gate、任一目标机 gate 或 PC 集成回归失败：

- 只暂停对应平台/架构的新归档，不把其他平台 pass 推断到失败目标。
- 保留对应平台上一版 CLI，不回切到 Java/Node/Web/API/WASM 路径。
- 修复 C++ CLI 后在受影响的真实目标机重新执行完整门禁，再恢复发布。
