# PC 端集成使用指南

本文面向 PC 客户端、联调、测试和发布团队，说明如何把 `kicad-symbol-toolkit` 作为随安装包携带的 CLI sidecar 接入 PC 软件。写法按团队最佳实践收敛为一份可执行 SOP：先明确职责和交付物，再固化调用契约、结果判断、异常处理和验收门禁。

核心结论：

- PC 生产环境使用随包 CLI sidecar，不依赖用户机器的全局 `node`、`npm`、`npx` 或 PATH。
- 标准业务链路固定为 `inspect -> validate -> convert --format gsch-symbol-lib`。
- PC 代码只通过进程 API 的参数数组启动工具，禁止拼接 shell 字符串。
- stdout 是唯一机器结果通道，必须解析 JSON；stderr 只作为短错误摘要和日志。
- 发布前用 `npm run pc:sidecar:smoke`、`npm run package:pc:dry-run` 和 `npm run release:matrix` 做门禁。

## 1. 适用范围

本指南覆盖 PC 侧把 KiCad/GSch 符号库文本导入、校验并导出为 GSch 文本文件的集成方式，重点是：

- KiCad `.kicad_sym` 导出为 `.gsch_symbol_lib`。
- 无扩展名 GSch fixture，例如 `4xxx`、`74xGxx`，按内容自动识别后导入和导出。
- Windows、macOS、Linux 上的 Node/Electron、Qt/C++、C#/.NET、Rust、Python 等宿主进程调用。

不在本指南范围内：

- PCB、footprint、SPICE、ERC replacement 或多人协同。
- 把 toolkit 做成 native dynamic library、WASM component 或长期 daemon。
- 让终端用户手动安装 Node 或手动执行命令。

## 2. 团队职责边界

| 角色 | 负责内容 | 必交付证据 |
| --- | --- | --- |
| Toolkit 团队 | 维护 CLI/SDK 契约、runtime zip、发布矩阵和 smoke gate。 | `pc-delivery/kicad-symbol-toolkit-runtime-0.1.0.zip`、`docs/release-regression-matrix.md`、`npm run pc:sidecar:smoke` 通过。 |
| PC 客户端团队 | 随安装包携带 runtime，封装进程调用服务，完成 UI 错误展示、超时、并发和日志。 | 宿主语言 wrapper、路径含空格用例、成功/失败/超时用例。 |
| QA/联调团队 | 用固定 fixture 和异常输入验证跨端行为。 | `tlp250.kicad_sym`、`4xxx`、`74xGxx`、非法输入、超大输入的验收记录。 |
| 发布负责人 | 锁定交付包版本，确认发布门禁和回归矩阵。 | `npm run release:matrix` 通过记录和产物版本记录。 |

任何 CLI 参数、stdout JSON 字段、格式 ID、退出码或交付目录变化，都必须同时更新本指南、发布回归矩阵和 PC sidecar smoke。

## 3. 交付物和目录规范

当前交付给 PC 团队的文件固定为：

```text
pc-delivery/kicad-symbol-toolkit-runtime-0.1.0.zip
```

解压后的目录应为：

```text
kicad-symbol-toolkit-runtime/
  package.json
  dist/
    cli.js                 # 唯一 CLI 主入口
    sdk.js
    ...
  dist-cjs/                # 仅供 PC 桥接层 require SDK 时使用
  node_modules/            # 生产依赖
```

`dist/cli.js` 是唯一 CLI 主入口。`dist-cjs/` 只用于 PC 主进程或桥接层直接 `require` SDK 的场景，不作为 CLI 入口。

当前 zip 不内置跨平台 Node 可执行文件。正式 PC 安装包必须满足下面两种方式之一：

- 把目标平台 Node runtime 放入安装目录。
- 复用 PC 主程序已内置的 Node/Electron Node runtime，并让 `nodePath` 指向该可执行文件。

## 4. PC 侧路径约定

PC 主程序启动时应解析并缓存以下绝对路径：

```text
toolDir  = <安装目录>/kicad-symbol-toolkit-runtime
nodePath = <toolDir>/node/node.exe      # Windows，若安装包内置 Node
nodePath = <toolDir>/node/node          # macOS / Linux，若安装包内置 Node
nodePath = <Electron 或宿主程序内置 Node> # 若复用宿主 Node
cliPath  = <toolDir>/dist/cli.js
```

人工联调时，如果本机已有 Node，可以临时使用：

```bash
node /path/to/kicad-symbol-toolkit-runtime/dist/cli.js <command> [options]
```

PC 生产代码不要这样写。生产代码必须使用应用自己定位到的 `nodePath`，并把 `cliPath` 作为第一个参数传入。

## 5. 标准业务链路

推荐把 PC 端按钮流程固化为一个应用服务，例如 `SymbolExportService`：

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

```bash
"<nodePath>" "<cliPath>" inspect --input "<input>" --input-format auto
```

校验输入是否可解析、可转换：

```bash
"<nodePath>" "<cliPath>" validate --input "<input>" --input-format auto
```

已知输入是 KiCad `.kicad_sym`，导出 `.gsch_symbol_lib`：

```bash
"<nodePath>" "<cliPath>" convert \
  --input "<input.kicad_sym>" \
  --input-format kicad-symbol-lib \
  --format gsch-symbol-lib \
  --filename "<name>" \
  --output "<name>.gsch_symbol_lib"
```

输入格式不确定时，让工具按内容自动识别：

```bash
"<nodePath>" "<cliPath>" convert \
  --input "<input>" \
  --input-format auto \
  --format gsch-symbol-lib \
  --filename "<name>" \
  --output "<name>.gsch_symbol_lib"
```

业务需要无后缀 GSch 文本文件时，只改输出路径：

```bash
"<nodePath>" "<cliPath>" convert \
  --input "<input.kicad_sym>" \
  --input-format kicad-symbol-lib \
  --format gsch-symbol-lib \
  --filename "<name>" \
  --output "<name>"
```

是否导出 GSch 只由 `--format gsch-symbol-lib` 决定，不依赖输出路径扩展名。推荐扩展名是 `.gsch_symbol_lib`，但可以按 PC 业务需要输出无后缀文本文件。

## 6. 宿主进程调用规范

所有宿主语言都遵循同一契约：

```text
program   = nodePath
arguments = [cliPath, ...toolArgs]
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

### 6.1 Node / Electron

```ts
import { spawn } from 'node:child_process';

function runToolkit(toolArgs: string[]) {
  return spawn(nodePath, [cliPath, ...toolArgs], {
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

### 6.2 Qt / C++

```cpp
QStringList arguments;
arguments << cliPath
          << "convert"
          << "--input" << inputPath
          << "--input-format" << "kicad-symbol-lib"
          << "--format" << "gsch-symbol-lib"
          << "--filename" << outputName
          << "--output" << outputPath;

QProcess process;
process.setProgram(nodePath);
process.setArguments(arguments);
process.start();
```

### 6.3 C# / .NET

```csharp
var startInfo = new ProcessStartInfo {
    FileName = nodePath,
    UseShellExecute = false,
    RedirectStandardOutput = true,
    RedirectStandardError = true
};

foreach (var arg in new[] {
    cliPath,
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

### 6.4 Rust

```rust
let output = std::process::Command::new(node_path)
    .args([
        cli_path,
        "convert",
        "--input", input_path,
        "--input-format", "kicad-symbol-lib",
        "--format", "gsch-symbol-lib",
        "--filename", output_name,
        "--output", output_path,
    ])
    .output()?;
```

### 6.5 Python

```python
result = subprocess.run(
    [
        node_path,
        cli_path,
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

## 7. 参数和格式 ID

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

## 8. stdout JSON 判断规则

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
      "path": "/project/output/TLP250.gsch_symbol_lib",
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

## 9. 安全和稳定性要求

PC 生产代码禁止：

- 调用 `npm`、`npx`、全局命令或用户机器 PATH。
- 使用 shell 字符串，例如 `"node cli.js convert ..."`。
- 让 WebView 或渲染进程直接拼接命令、访问任意路径或启动工具。
- 把输入文件里的 URL、路径或文本内容当作命令执行。

PC 端必须实现：

- 输入输出统一按 UTF-8 处理。
- 使用绝对路径或 PC 应用生成的受控路径。
- 设置超时，建议从 15 秒开始；超时后终止子进程并展示可恢复错误。
- 设置并发上限，批量导出不要无限并发。
- stdout/stderr 设置合理内存上限，避免异常大输出耗尽内存。
- 大文件导入按产品限制显式设置 `--max-bytes`，默认上限是 10 MiB。
- 日志记录命令、参数、exit code、stderr 摘要和 diagnostics code，但不要记录用户敏感路径之外的文件内容。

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

Toolkit 仓库侧发布门禁：

```bash
npm run pc:sidecar:smoke
npm run package:pc:dry-run
npm run release:matrix
```

其中 `pc:sidecar:smoke` 会通过真实子进程验证参数数组调用、GSch 文件导出、stdout artifact 和 1/2/3 错误码分层。

## 11. 故障排查

| 现象 | 常见原因 | 处理方式 |
| --- | --- | --- |
| stdout 不是 JSON | 调错入口、进程崩溃、把 stderr 当 stdout、shell 启动失败。 | 确认入口是 `dist/cli.js`，分离 stdout/stderr，记录原始 exit code。 |
| `exitCode === 2` | 参数名、格式 ID 或命令拼错。 | 视为 PC 集成代码缺陷，修正 wrapper 参数。 |
| `exitCode === 3` | 路径不存在、权限不足、输出目录不可写或超过 `--max-bytes`。 | 检查受控路径、权限、文件大小和 UTF-8 输入。 |
| `ok === false` 且 `exitCode === 1` | 输入格式无法解析或存在阻断诊断。 | 把 `diagnostics` 展示给用户，不继续 convert。 |
| 没有 `outputFiles` | 未传 `--output`、传了 `--output -`，或导出内容进入 `artifacts.content`。 | PC 文件导出场景固定传具体输出路径。 |
| 路径有空格时失败 | 使用了 shell 字符串或手工转义错误。 | 改成进程 API 参数数组。 |
| UI 卡住或批量导出卡死 | 未设置超时、并发上限或 stdout 内存上限。 | 在 PC wrapper 中加入超时、队列和输出大小限制。 |

## 12. 版本和变更管理

- 当前 runtime 版本为 `0.1.0`，PC 集成时应记录 zip 文件来源和版本。
- CLI JSON `schemaVersion` 当前为 `1.0`，PC wrapper 应保留兼容判断入口。
- 新增或修改格式 ID、命令、退出码、JSON 字段时，必须同步更新本指南、`docs/release-regression-matrix.md` 和 PC sidecar smoke。
- 交付给 PC 团队的新 zip 必须重新跑发布门禁，不能只替换 `dist/cli.js` 单文件。
