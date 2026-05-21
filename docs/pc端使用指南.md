# PC 端 Windows 单 exe 使用指南

本文说明 PC 端如何使用 `kicad-symbol-toolkit-win-x64.exe` 完成 KiCad 符号库、GSch 符号库和 DISA 符号包之间的导入、校验与转换。

## 1. 核心结论

- 交付给 Windows PC 的唯一运行程序是 `kicad-symbol-toolkit-win-x64.exe`。
- 目标机器不需要安装 Node.js、pnpm、npm 或源码仓库。
- 这是 Windows x64 控制台程序，不是 GUI 程序。不要让终端用户双击运行，应由 PowerShell、CMD 或 PC 客户端进程 API 调用。
- 机器可读结果固定输出到 stdout，格式为 JSON。
- stderr 只用于短错误摘要和日志，不应作为业务结果来源。
- PC 客户端必须用进程 API 的参数数组调用 exe，禁止拼接 shell 字符串。

## 2. 当前支持范围

### 2.1 支持的输入格式

| 输入格式 | `--input-format` | 典型文件 |
| --- | --- | --- |
| 自动识别 | `auto` | 推荐用于普通文件导入 |
| KiCad 符号库 | `kicad-symbol-lib` | `.kicad_sym` |
| GSch 符号库 | `gsch-symbol-lib` | `.gsch_symbol_lib` 或无扩展名文本 |
| DISA JSON 符号包 | `disa-json-dsym` | `.json.dsym` |
| DISA XML 符号包 | `disa-xml-dsym` | `.xml.dsym` |
| KiCad 原理图 | `kicad-schematic` | `.kicad_sch` |

注意：DISA JSON 输入支持标准 JSON，也兼容常见 `.json.dsym` 样例中的 `//` / `/* */` 注释和尾逗号。已知场景建议显式传 `--input-format disa-json-dsym`。

### 2.2 支持的输出格式

| 输出格式 | `--format` | 典型文件 |
| --- | --- | --- |
| KiCad 符号库 | `kicad-symbol-lib` | `.kicad_sym` |
| GSch 符号库 | `gsch-symbol-lib` | `.gsch_symbol_lib` |
| DISA JSON 符号包 | `disa-json-dsym` | `.json.dsym` |
| DISA XML 符号包 | `disa-xml-dsym` | `.xml.dsym` |
| 符号库 IR JSON | `symbol-ir-json` | `.json` |
| KiCad 原理图 | `kicad-schematic` | `.kicad_sch` |
| 原理图 IR JSON | `schematic-ir-json` | `.json` |

符号库主链路支持：

```text
KiCad .kicad_sym -> GSch .gsch_symbol_lib / DISA JSON / DISA XML
GSch .gsch_symbol_lib -> KiCad .kicad_sym / DISA JSON / DISA XML
DISA XML .xml.dsym -> KiCad .kicad_sym / GSch .gsch_symbol_lib
DISA JSON .json.dsym -> KiCad .kicad_sym / GSch .gsch_symbol_lib / DISA XML
```

## 3. 交付物与安装位置

构建产物位于：

```text
dist-exe/kicad-symbol-toolkit-win-x64.exe
```

建议 PC 安装包内放置为：

```text
<安装目录>\
  tools\
    kicad-symbol-toolkit\
      kicad-symbol-toolkit-win-x64.exe
```

PC 客户端启动时解析绝对路径，例如：

```text
exePath = <安装目录>\tools\kicad-symbol-toolkit\kicad-symbol-toolkit-win-x64.exe
```

不要依赖用户配置 PATH。

## 4. 命令总览

通用命令格式：

```powershell
.\kicad-symbol-toolkit-win-x64.exe <command> [options]
```

支持的命令：

| 命令 | 用途 |
| --- | --- |
| `inspect` | 识别输入格式、文档类型、符号数量和诊断信息 |
| `validate` | 校验输入是否能被解析为内部文档 |
| `import` | 导入输入并在 stdout JSON 中返回 IR |
| `export` | 按默认格式导出，符号库默认导出 `symbol-ir-json` |
| `convert` | 显式指定目标格式并导出，PC 业务优先使用此命令 |

通用选项：

| 选项 | 说明 |
| --- | --- |
| `-i, --input <path|->` | 输入路径。省略或使用 `-` 时从 stdin 读取 UTF-8 文本 |
| `-o, --output <path|->` | 输出文件或输出目录。省略或使用 `-` 时把 artifact 内容放入 stdout JSON |
| `--input-format <format>` | 输入格式。建议已知场景显式指定，不确定时使用 `auto` |
| `-f, --format <format>` | 输出格式。`convert` 必须至少指定一个，多个格式可逗号分隔 |
| `--filename <name>` | 输出 artifact 的基础文件名 |
| `--max-bytes <bytes>` | 输入大小限制，默认 `10485760` |
| `--space <n>` | JSON / DISA 序列化缩进空格数 |
| `-h, --help` | 输出帮助信息 |

## 5. 快速验证

在 Windows PowerShell 中进入 exe 所在目录。

识别 KiCad 符号库：

```powershell
.\kicad-symbol-toolkit-win-x64.exe inspect `
  --input tlp250.kicad_sym `
  --input-format kicad-symbol-lib
```

校验 GSch 符号库：

```powershell
.\kicad-symbol-toolkit-win-x64.exe validate `
  --input 74xGxx `
  --input-format gsch-symbol-lib
```

识别 DISA XML 符号包：

```powershell
.\kicad-symbol-toolkit-win-x64.exe inspect `
  --input video_schlib_VCC.xml.dsym `
  --input-format disa-xml-dsym
```

识别 DISA JSON 符号包：

```powershell
.\kicad-symbol-toolkit-win-x64.exe inspect `
  --input video_schlib_VCC.json.dsym `
  --input-format disa-json-dsym
```

如果输入文件扩展名可靠，也可以用自动识别：

```powershell
.\kicad-symbol-toolkit-win-x64.exe inspect `
  --input tlp250.kicad_sym `
  --input-format auto
```

## 6. KiCad、GSch 与 DISA 互转示例

### 6.1 KiCad `.kicad_sym` 转 GSch 与 DISA

一次输出 GSch、DISA JSON 和 DISA XML：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input tlp250.kicad_sym `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib,disa-json-dsym,disa-xml-dsym `
  --filename tlp250 `
  --output out
```

输出目录示例：

```text
out\
  tlp250.gsch_symbol_lib
  tlp250.json.dsym
  tlp250.xml.dsym
```

只导出 GSch：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input tlp250.kicad_sym `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib `
  --filename tlp250 `
  --output out\tlp250.gsch_symbol_lib
```

### 6.2 GSch `.gsch_symbol_lib` 转 KiCad 与 DISA

一次输出 KiCad、DISA JSON 和 DISA XML：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input 74xGxx `
  --input-format gsch-symbol-lib `
  --format kicad-symbol-lib,disa-json-dsym,disa-xml-dsym `
  --filename 74xGxx `
  --output out
```

输出说明：

- `kicad-symbol-lib` 会生成一个 `.kicad_sym` 符号库文件。
- `disa-json-dsym` 和 `disa-xml-dsym` 会按符号逐个生成 DISA 符号包。
- 当一个输入库包含多个符号时，`--output` 应传目录，而不是单个文件路径。

只导出 KiCad：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input 74xGxx `
  --input-format gsch-symbol-lib `
  --format kicad-symbol-lib `
  --filename 74xGxx `
  --output out\74xGxx.kicad_sym
```

### 6.3 DISA XML `.xml.dsym` 转 KiCad 与 GSch

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input video_schlib_VCC.xml.dsym `
  --input-format disa-xml-dsym `
  --format kicad-symbol-lib,gsch-symbol-lib `
  --filename video_schlib_VCC `
  --output out
```

输出目录示例：

```text
out\
  video_schlib_VCC.kicad_sym
  video_schlib_VCC.gsch_symbol_lib
```

只导出 GSch：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input video_schlib_VCC.xml.dsym `
  --input-format disa-xml-dsym `
  --format gsch-symbol-lib `
  --filename video_schlib_VCC `
  --output out\video_schlib_VCC.gsch_symbol_lib
```

### 6.4 DISA JSON `.json.dsym` 转 KiCad 与 GSch

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input video_schlib_VCC.json.dsym `
  --input-format disa-json-dsym `
  --format kicad-symbol-lib,gsch-symbol-lib `
  --filename video_schlib_VCC `
  --output out
```

输出目录示例：

```text
out\
  video_schlib_VCC.kicad_sym
  video_schlib_VCC.gsch_symbol_lib
```

只导出 KiCad：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input video_schlib_VCC.json.dsym `
  --input-format disa-json-dsym `
  --format kicad-symbol-lib `
  --filename video_schlib_VCC `
  --output out\video_schlib_VCC.kicad_sym
```

### 6.5 输出到 stdout

省略 `--output` 或设置 `--output -` 时，artifact 内容会包含在 stdout JSON 的 `artifacts[].content` 中。

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input tlp250.kicad_sym `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib `
  --filename tlp250
```

适合调试和小文件，不建议 PC 客户端在大文件场景使用。

## 7. 输出规则

### 7.1 单 artifact

如果只生成一个 artifact，并且传入 `--output out\file.ext`，工具会把内容写入该文件。

示例：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input tlp250.kicad_sym `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib `
  --filename tlp250 `
  --output out\tlp250.gsch_symbol_lib
```

### 7.2 多 artifact

如果生成多个 artifact，`--output` 会被解释为目录。

示例：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input tlp250.kicad_sym `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib,disa-xml-dsym `
  --filename tlp250 `
  --output out
```

### 7.3 文件名规则

- `--filename` 是基础名称，不需要带扩展名。
- KiCad 输出自动加 `.kicad_sym`。
- GSch 输出自动加 `.gsch_symbol_lib`。
- DISA JSON 输出自动加 `.json.dsym`。
- DISA XML 输出自动加 `.xml.dsym`。
- 当 DISA 输出来自多符号库时，工具按每个符号名称生成独立 DISA 文件。

## 8. stdout JSON 契约

所有命令都会向 stdout 输出 JSON。PC 客户端必须解析 JSON 后再判断业务结果。

成功结果示例：

```json
{
  "schemaVersion": "1.0",
  "command": "convert",
  "ok": true,
  "exitCode": 0,
  "formatId": "kicad-symbol-lib",
  "kind": "symbol-library",
  "diagnostics": [],
  "artifacts": [
    {
      "formatId": "gsch-symbol-lib",
      "filename": "tlp250.gsch_symbol_lib",
      "contentType": "application/x-gsch-symbol-library;charset=utf-8",
      "sizeBytes": 9526,
      "diagnostics": []
    }
  ],
  "outputFiles": [
    {
      "path": "C:\\work\\out\\tlp250.gsch_symbol_lib",
      "filename": "tlp250.gsch_symbol_lib",
      "formatId": "gsch-symbol-lib",
      "sizeBytes": 9526
    }
  ]
}
```

关键字段：

| 字段 | 说明 |
| --- | --- |
| `schemaVersion` | 输出 JSON schema 版本 |
| `command` | 本次执行命令 |
| `ok` | 业务是否成功 |
| `exitCode` | 工具建议进程退出码 |
| `formatId` | 识别到的输入格式 |
| `kind` | 文档类型，符号库为 `symbol-library` |
| `metrics` | 输入规模和诊断数量 |
| `diagnostics` | 全局诊断 |
| `artifacts` | 导出的 artifact 摘要，stdout 输出时可能含 `content` |
| `outputFiles` | 写入磁盘的文件列表 |

## 9. 退出码与错误处理

| 退出码 | 含义 | PC 端处理 |
| --- | --- | --- |
| `0` | 成功 | 读取 `outputFiles` 或 `artifacts` |
| `1` | 输入可读但解析、校验或转换失败 | 展示 `diagnostics`，允许用户修正输入 |
| `2` | 命令行参数错误 | 记录为客户端调用 bug |
| `3` | IO 或未捕获执行错误 | 提示重试并记录日志 |

不要只看进程退出码。推荐同时检查：

```text
processExitCode == 0
stdoutJson.ok == true
stdoutJson.exitCode == 0
stdoutJson.diagnostics 中没有 severity == "blocking"
```

## 10. PC 宿主进程调用规范

所有宿主语言都应遵循同一规则：

```text
program = exePath
arguments = 参数数组
shell = false
stdin = ignore 或受控 UTF-8 文本
stdout = pipe，必须解析 JSON
stderr = pipe，只做日志
timeout = 由 PC 客户端设置
workingDirectory = 由 PC 客户端设置为受控目录
```

不要这样做：

```text
cmd.exe /c "<exePath> convert --input " + userInput
```

应使用参数数组，避免路径空格、转义错误和命令注入。

### 10.1 Node / Electron

```ts
import { spawn } from 'node:child_process';

const child = spawn(exePath, [
  'convert',
  '--input', inputPath,
  '--input-format', 'kicad-symbol-lib',
  '--format', 'gsch-symbol-lib',
  '--filename', outputName,
  '--output', outputPath
], {
  stdio: ['ignore', 'pipe', 'pipe'],
  windowsHide: true,
  shell: false
});
```

### 10.2 C# / .NET

```csharp
var startInfo = new ProcessStartInfo {
    FileName = exePath,
    UseShellExecute = false,
    RedirectStandardOutput = true,
    RedirectStandardError = true,
    CreateNoWindow = true
};

foreach (var arg in new[] {
    "convert",
    "--input", inputPath,
    "--input-format", "kicad-symbol-lib",
    "--format", "gsch-symbol-lib",
    "--filename", outputName,
    "--output", outputPath
}) {
    startInfo.ArgumentList.Add(arg);
}

using var process = Process.Start(startInfo);
```

### 10.3 Qt / C++

```cpp
QStringList arguments;
arguments << "convert"
          << "--input" << inputPath
          << "--input-format" << "kicad-symbol-lib"
          << "--format" << "gsch-symbol-lib"
          << "--filename" << outputName
          << "--output" << outputPath;

QProcess process;
process.setProgram(exePath);
process.setArguments(arguments);
process.start();
```

### 10.4 Rust

```rust
let output = std::process::Command::new(exe_path)
    .args([
        "convert",
        "--input", input_path,
        "--input-format", "kicad-symbol-lib",
        "--format", "gsch-symbol-lib",
        "--filename", output_name,
        "--output", output_path,
    ])
    .output()?;
```

## 11. 推荐业务流程

PC 客户端的“转换符号库”功能建议封装为服务：

```text
用户选择输入文件
  -> PC 客户端复制到受控临时目录或校验路径
  -> inspect 识别格式和规模
  -> validate 校验可解析
  -> convert 写入目标格式
  -> 解析 stdout JSON
  -> 展示成功文件列表或 diagnostics
```

KiCad / GSch / DISA XML / DISA JSON 已知格式场景，建议显式传 `--input-format`。用户上传未知格式时，先用 `inspect --input-format auto`。

## 12. 安全与稳定性要求

- 输入文件必须来自用户明确选择或 PC 客户端受控目录。
- 输出路径必须位于 PC 客户端允许写入的目录。
- 给进程设置超时，避免异常大文件或损坏输入导致长时间等待。
- 保留 stdout JSON、stderr 和退出码作为联调日志。
- 生产环境不要把用户输入路径拼接进 shell 命令。
- `--max-bytes` 默认限制是 `10485760` 字节，超大文件需由产品流程明确允许后再提高。

## 13. 发布与限制

- 当前 exe 是 Windows x64 控制台程序，只能在 Windows x64 上直接运行。
- macOS 或 Linux 只能用于构建、打包和检查 PE 文件，不能直接执行该 exe。
- 当前 exe 未做代码签名，发布给外部用户前应补充签名流程，否则可能被 SmartScreen 或企业安全策略拦截。
- DISA XML 和 DISA JSON 都支持输入和输出；DISA 输出仍按单个符号生成 `.xml.dsym` 或 `.json.dsym`。
- PCB、封装、仿真、ERC 和完整原理图编辑不属于本 exe 的符号库互转能力。

## 14. 常见问题

### 双击 exe 没反应

这是正常现象。该程序需要命令行参数，并把结果输出到 stdout。请在 PowerShell、CMD 或 PC 客户端进程 API 中调用。

### 为什么多符号库导出 DISA 会生成很多文件

DISA 符号包是按单个符号导出的。一个 GSch 或 KiCad 符号库如果包含多个符号，导出 DISA JSON/XML 时会为每个符号生成一个 `.json.dsym` 或 `.xml.dsym` 文件。

### 输出路径带不带扩展名是否影响格式

不影响。实际输出格式由 `--format` 决定。扩展名只影响保存路径和用户识别。

### 能否读取 DISA JSON

可以。使用 `--input-format disa-json-dsym` 显式读取 `.json.dsym`，也可以在文件扩展名为 `.json.dsym` 或内容以 `{` 开头时交给 `--input-format auto` 自动识别。

### 如何判断转换成功

同时满足：

```text
进程退出码为 0
stdout JSON 中 ok 为 true
stdout JSON 中 exitCode 为 0
diagnostics 没有 blocking
需要写文件时 outputFiles 列表非空且目标文件存在
```
