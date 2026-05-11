# Windows 单 exe 使用指南

本文面向 PC 客户端、联调、测试和发布团队，说明如何使用 `kicad-symbol-toolkit-win-x64.exe` 在 Windows PC 上导入、校验和转换 KiCad/GSch 符号库文件。

核心结论：

- PC 使用方只需要一个 Windows x64 控制台程序：`kicad-symbol-toolkit-win-x64.exe`。
- 目标电脑不需要安装 Node.js、npm、npx，也不需要配置 PATH。
- 这是命令行工具，不是 GUI 程序；不要让终端用户双击运行，应由 PowerShell/CMD 或 PC 软件进程 API 调用。
- 标准业务链路固定为 `inspect -> validate -> convert --format gsch-symbol-lib`。
- stdout 是唯一机器结果通道，必须解析 JSON；stderr 只作为短错误摘要和日志。
- PC 代码必须通过进程 API 的参数数组启动 exe，禁止拼接 shell 字符串。

## 1. 交付物

当前 Windows 单 exe 交付物位于：

```text
dist-exe/
  kicad-symbol-toolkit-win-x64.exe
  kicad-symbol-toolkit-win-x64.zip
```

其中：

- `kicad-symbol-toolkit-win-x64.exe` 是实际可执行文件。
- `kicad-symbol-toolkit-win-x64.zip` 只用于分发压缩，解压后得到同一个 exe。
- `dist-exe/` 是构建产物目录，不应提交到 Git。

建议 PC 安装包内目录：

```text
<安装目录>/
  tools/
    kicad-symbol-toolkit/
      kicad-symbol-toolkit-win-x64.exe
```

PC 程序启动时解析并缓存绝对路径：

```text
exePath = <安装目录>/tools/kicad-symbol-toolkit/kicad-symbol-toolkit-win-x64.exe
```

## 2. 快速手工验证

在 Windows PowerShell 中进入 exe 所在目录：

```powershell
.\kicad-symbol-toolkit-win-x64.exe inspect --input tlp250.kicad_sym
```

转换 KiCad 符号库为 GSch：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input tlp250.kicad_sym `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib `
  --filename TLP250 `
  --output TLP250.gsch_symbol_lib
```

转换无扩展名 GSch fixture：

```powershell
.\kicad-symbol-toolkit-win-x64.exe convert `
  --input 74xGxx `
  --input-format gsch-symbol-lib `
  --format gsch-symbol-lib `
  --filename 74xGxx `
  --output "$env:TEMP\74xGxx.gsch_symbol_lib"
```

CMD 写法：

```bat
kicad-symbol-toolkit-win-x64.exe inspect --input tlp250.kicad_sym
```

双击 exe 通常只会看到窗口一闪而过，因为它需要命令行参数并把 JSON 结果输出到 stdout。

## 3. 适用范围

本指南覆盖：

- Windows x64 PC 软件随安装包携带单 exe。
- KiCad `.kicad_sym` 导入、校验并导出为 `.gsch_symbol_lib`。
- 无扩展名 GSch 文本，例如 `4xxx`、`74xGxx`，按内容识别后导入和导出。
- Node/Electron、Qt/C++、C#/.NET、Rust、Python 等宿主进程调用 exe。

不在本指南范围内：

- Windows 安装包制作、代码签名和自动更新。
- macOS/Linux 可执行文件。
- PCB、footprint、SPICE、ERC replacement 或多人协同。
- native dynamic library、WASM component 或长期 daemon。

## 4. 标准业务链路

推荐 PC 端把“导出 GSch”按钮封装为一个服务，例如 `SymbolExportService`：

```text
用户点击“导出 GSch”
  -> PC 主进程生成受控输入路径和输出路径
  -> inspect 识别格式和文件规模
  -> validate 校验输入可解析、可转换
  -> convert --format gsch-symbol-lib 写出 GSch 文件
  -> 解析 stdout JSON
  -> 按 ok / exitCode / diagnostics / outputFiles 更新 UI
```

识别输入格式和规模：

```powershell
& $exePath inspect --input $inputPath --input-format auto
```

校验输入是否可解析、可转换：

```powershell
& $exePath validate --input $inputPath --input-format auto
```

已知输入是 KiCad `.kicad_sym`，导出 `.gsch_symbol_lib`：

```powershell
& $exePath convert `
  --input $inputPath `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib `
  --filename $outputName `
  --output $outputPath
```

输入格式不确定时，让工具按内容自动识别：

```powershell
& $exePath convert `
  --input $inputPath `
  --input-format auto `
  --format gsch-symbol-lib `
  --filename $outputName `
  --output $outputPath
```

业务需要无后缀 GSch 文本文件时，只改输出路径：

```powershell
& $exePath convert `
  --input $inputPath `
  --input-format kicad-symbol-lib `
  --format gsch-symbol-lib `
  --filename $outputName `
  --output $outputName
```

是否导出 GSch 只由 `--format gsch-symbol-lib` 决定，不依赖输出路径扩展名。推荐扩展名是 `.gsch_symbol_lib`，但可以按 PC 业务需要输出无后缀文本文件。

## 5. 宿主进程调用规范

所有宿主语言都遵循同一契约：

```text
program   = exePath
arguments = [...toolArgs]
shell     = false
stdin     = ignore 或受控 UTF-8 文本
stdout    = pipe，必须解析 JSON
stderr    = pipe，仅作为短日志
```

通用导出参数：

```text
toolArgs = [
  'convert',
  '--input', inputPath,
  '--input-format', 'kicad-symbol-lib',
  '--format', 'gsch-symbol-lib',
  '--filename', outputName,
  '--output', outputPath
]
```

如果不能确定输入格式，把 `--input-format` 改为 `auto`。

### 5.1 Node / Electron

```ts
import { spawn } from 'node:child_process';

function runToolkit(toolArgs: string[]) {
  return spawn(exePath, toolArgs, {
    stdio: ['ignore', 'pipe', 'pipe'],
    windowsHide: true,
    shell: false
  });
}

const child = runToolkit([
  'convert',
  '--input', inputPath,
  '--input-format', 'kicad-symbol-lib',
  '--format', 'gsch-symbol-lib',
  '--filename', outputName,
  '--output', outputPath
]);
```

### 5.2 Qt / C++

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

### 5.3 C# / .NET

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

var process = Process.Start(startInfo);
```

### 5.4 Rust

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

### 5.5 Python

```python
result = subprocess.run(
    [
        exe_path,
        "convert",
        "--input", input_path,
        "--input-format", "kicad-symbol-lib",
        "--format", "gsch-symbol-lib",
        "--filename", output_name,
        "--output", output_path,
    ],
    check=False,
    capture_output=True,
    text=True,
)
```

不要把整条命令拼成字符串交给 shell。路径里有空格、括号或非 ASCII 字符时，参数数组调用仍应正常工作；shell 字符串是这类问题的主要来源。

## 6. 命令、参数和格式 ID

支持的命令：

| 命令 | 用途 |
| --- | --- |
| `inspect` | 识别输入格式、文档类型、规模和诊断信息。 |
| `validate` | 校验输入是否可解析、可用于后续转换。 |
| `convert` | 读取输入并写出指定格式 artifact，PC 导出 GSch 时最常用。 |
| `import` | 把输入转换为 stdout JSON 中的 IR 文档。 |
| `export` | 根据输入导出默认或指定 artifact。 |

PC 端常用格式 ID：

| Format ID | 用途 |
| --- | --- |
| `auto` | 自动识别 KiCad/GSch/DISA 等受支持文本，推荐用于 `inspect` 和 `validate`。 |
| `kicad-symbol-lib` | KiCad `.kicad_sym` 符号库。已知输入是 KiCad 文件时使用。 |
| `gsch-symbol-lib` | GSch 符号库文本。导出 GSch 时 `--format` 固定传这个值。 |

常用参数：

| 参数 | 说明 |
| --- | --- |
| `--input, -i <path|->` | 输入文件路径；传 `-` 时从 stdin 读取 UTF-8。 |
| `--input-format <format>` | 输入格式，PC 端优先用 `auto` 或 `kicad-symbol-lib`。 |
| `--format, -f <format>` | 导出格式；GSch 固定传 `gsch-symbol-lib`。 |
| `--filename <name>` | 输出文件基础名，建议使用不带扩展名的符号库名。 |
| `--output, -o <path|->` | 输出路径；传 `-` 或省略时 artifact 内容进入 stdout JSON。 |
| `--max-bytes <bytes>` | 输入大小限制，默认 `10485760`。 |
| `--space <n>` | JSON artifact 缩进空格数，只影响可读性。 |

大输出建议始终使用 `--output <path>` 写文件，不要把完整 GSch 内容塞进 stdout JSON 或 UI IPC。

## 7. stdout JSON 判断规则

所有业务命令都会把机器可读结果写到 stdout。失败时 PC 端也应优先解析 stdout JSON，再结合子进程退出码和 stderr 日志。

PC 端必读字段：

| 字段 | 判断方式 |
| --- | --- |
| `schemaVersion` | 当前为 `1.0`，用于未来兼容判断。 |
| `command` | 本次执行的命令，例如 `inspect`、`validate`、`convert`。 |
| `ok` | `true` 表示没有阻断级诊断；`false` 时不要继续导出或提示成功。 |
| `exitCode` | 工具约定退出码，应与子进程退出码一致。 |
| `diagnostics` | 结构化诊断列表，失败和警告展示优先读取它。 |
| `artifacts` | stdout 输出模式或导出元信息；未写文件时内容可能在这里。 |
| `outputFiles` | 使用 `--output <path>` 写文件时返回实际输出路径、格式和字节数。 |

GSch 文件写出成功的最小判断：

```text
processExitCode === 0
json.ok === true
json.exitCode === 0
json.outputFiles 中存在 formatId === 'gsch-symbol-lib' 的文件
```

典型成功结果：

```json
{
  "schemaVersion": "1.0",
  "command": "convert",
  "ok": true,
  "exitCode": 0,
  "diagnostics": [],
  "outputFiles": [
    {
      "path": "C:\\Users\\demo\\Desktop\\TLP250.gsch_symbol_lib",
      "filename": "TLP250.gsch_symbol_lib",
      "formatId": "gsch-symbol-lib",
      "sizeBytes": 1234
    }
  ]
}
```

退出码约定：

| Code | 含义 | PC 处理 |
| --- | --- | --- |
| `0` | 成功。 | 读取 `outputFiles`，提示导出完成。 |
| `1` | 解析、校验或导出出现阻断级诊断。 | 展示 `diagnostics`，阻断当前动作。 |
| `2` | 命令参数错误。 | 记录为 PC 集成代码问题，通常不展示为用户文件错误。 |
| `3` | 文件读写、权限、编码或大小限制错误。 | 检查路径、权限、UTF-8 和 `--max-bytes`。 |

诊断项通常包含 `severity`、`code`、`message`、`formatId`、`path`、`position`、`details`。PC 界面优先展示 `severity`、`code`、`message`，有 `position` 时可定位到源文件行列。

## 8. Windows 分发注意事项

- 当前 exe 是 Windows x64 控制台程序，只面向 64 位 Windows。
- 当前 exe 未代码签名，首次运行可能出现 Windows Defender、SmartScreen 或杀毒软件的未知发布者提示。
- 如果客户环境拦截未签名 exe，应追加代码签名或安装包白名单策略。
- 不要要求用户安装 Node.js；exe 内已经包含所需 Node runtime 和业务代码。
- 不要依赖当前工作目录。PC 程序应传入绝对输入路径和绝对输出路径。

## 9. 安全和稳定性要求

PC 生产代码禁止：

- 调用 `npm`、`npx`、全局命令或用户机器 PATH。
- 使用 shell 字符串，例如 `"kicad-symbol-toolkit-win-x64.exe convert ..."`。
- 让 WebView 或渲染进程直接拼接命令、访问任意路径或启动工具。
- 把输入文件里的 URL、路径或文本内容当作命令执行。

PC 端必须实现：

- 输入输出统一按 UTF-8 处理。
- 使用绝对路径或 PC 应用生成的受控路径。
- 设置超时，建议从 15 秒开始；超时后终止子进程并展示可恢复错误。
- 设置并发上限，批量导出不要无限并发。
- stdout/stderr 设置合理内存上限，避免异常大输出耗尽内存。
- 大文件导入按产品限制显式设置 `--max-bytes`，默认上限是 10 MiB。
- 日志记录 exe 路径、参数、exit code、stderr 摘要和 diagnostics code，但不要记录用户敏感文件内容。

## 10. 验收清单

PC 团队接入完成前至少验证：

- `inspect --input <input> --input-format auto` 返回合法 stdout JSON。
- `validate --input <input> --input-format auto` 返回合法 stdout JSON。
- `convert --input <input.kicad_sym> --input-format kicad-symbol-lib --format gsch-symbol-lib --filename <name> --output <name>.gsch_symbol_lib` 能写出文件。
- `convert --input <input.kicad_sym> --input-format kicad-symbol-lib --format gsch-symbol-lib --filename <name> --output <name>` 能写出无后缀 GSch 文本文件。
- 无扩展名 `4xxx`、`74xGxx` 可以通过 `--input-format auto` 或 `gsch-symbol-lib` 导入和导出。
- 成功导出时 `ok === true`、`exitCode === 0`，且 `outputFiles` 包含 `formatId === 'gsch-symbol-lib'`。
- 参数错误返回 `exitCode === 2`，stdout 仍是 JSON。
- 超过 `--max-bytes` 返回 `exitCode === 3` 或等价 I/O 错误诊断。
- Windows 路径包含空格时仍能正常处理。
- 失败路径优先展示 stdout JSON 的 `diagnostics`。
- 在无 Node.js 环境的干净 Windows x64 机器上可以直接运行 exe。

Toolkit 仓库侧发布门禁：

```bash
npm run build:packages
npm run build:exe:win
npm run pc:exe:smoke
```

如果在非 Windows 机器上只做 SEA 预检查，可运行：

```bash
npm run build:exe:win -- --prep-only
node dist-exe/sea-main.cjs inspect --input tlp250.kicad_sym
```

最终 exe 运行验证必须在 Windows x64 上执行。

## 11. 故障排查

| 现象 | 常见原因 | 处理方式 |
| --- | --- | --- |
| 双击后一闪而过 | exe 是 CLI，不是 GUI。 | 用 PowerShell/CMD 或 PC 软件进程 API 调用。 |
| stdout 不是 JSON | 调错文件、进程被系统拦截、把 stderr 当 stdout、shell 启动失败。 | 确认入口是 `kicad-symbol-toolkit-win-x64.exe`，分离 stdout/stderr，记录原始 exit code。 |
| `exitCode === 2` | 参数名、格式 ID 或命令拼错。 | 视为 PC 集成代码缺陷，修正 wrapper 参数。 |
| `exitCode === 3` | 路径不存在、权限不足、输出目录不可写或超过 `--max-bytes`。 | 检查受控路径、权限、文件大小和 UTF-8 输入。 |
| `ok === false` 且 `exitCode === 1` | 输入格式无法解析或存在阻断诊断。 | 把 `diagnostics` 展示给用户，不继续 convert。 |
| 没有 `outputFiles` | 未传 `--output`、传了 `--output -`，或导出内容进入 `artifacts.content`。 | PC 文件导出场景固定传具体输出路径。 |
| 路径有空格时失败 | 使用了 shell 字符串或手工转义错误。 | 改成进程 API 参数数组。 |
| Windows 提示未知发布者 | exe 未代码签名。 | 内部测试可允许运行；正式客户分发建议补代码签名。 |
| UI 卡住或批量导出卡死 | 未设置超时、并发上限或 stdout 内存上限。 | 在 PC wrapper 中加入超时、队列和输出大小限制。 |

## 12. 版本和变更管理

- 当前 toolkit 版本为 `0.1.0`，PC 集成时应记录 exe 或 zip 文件来源、版本和 SHA256。
- CLI JSON `schemaVersion` 当前为 `1.0`，PC wrapper 应保留兼容判断入口。
- 新增或修改格式 ID、命令、退出码、JSON 字段时，必须同步更新本指南、发布回归矩阵和 exe smoke。
- 交付给 PC 团队的新 exe 必须重新跑 Windows smoke，不能只替换旧文件。
