# Windows EXE Java 调用速查

```powershell
kicad-symbol-toolkit.exe convert --input "C:\work\input.json.dsym" --format gsch-symbol-lib --output "C:\work\output.gsym"
```

## 参数

本指南只说明“文件转文件”调用。Java 中必须把每个参数和值分别放入参数数组。

| 类别 | 参数 | 说明 |
| --- | --- | --- |
| 必填 | `convert` | 转换命令 |
| 必填 | `--input` / `-i` | 输入文件路径 |
| 必填 | `--format` / `-f` | 输出格式 |
| 必填 | `--output` / `-o` | 输出文件路径 |
| 可省略（默认） | `--input-format auto` | 自动识别输入格式 |
| 可省略（默认） | `--max-bytes 10485760` | 最大输入字节数，默认 10 MiB |

程序启动时先运行一次 `kicad-symbol-toolkit.exe --version`，确认 EXE 可启动并解析其 stdout JSON。

## 最小 Java 8 调用

```java
List<String> command = Arrays.asList(
    "C:\\Program Files\\KiCad Toolkit\\kicad-symbol-toolkit.exe",
    "convert",
    "--input", "C:\\work\\input.json.dsym",
    "--format", "gsch-symbol-lib",
    "--output", "C:\\work\\output.gsym"
);
Process process = new ProcessBuilder(command).start();
```

不要经过 `cmd.exe` 或其他 shell，也不要拼接命令字符串；包含中文、空格的路径仍作为一个独立数组元素传递。生产代码必须并发读取 stdout 和 stderr，避免管道阻塞。并发读取、超时、完整 JSON 解析和安全发布的完整实现见随包 `docs/ProcessBuilderExample.java`。

## 格式速查

| 转换 | `--input-format`（可省略为 `auto`） | `--format` | 输出 |
| --- | --- | --- | --- |
| JSON DSYM → GSYM | `disa-json-dsym` | `gsch-symbol-lib` 或 `auto` | `.gsym` |
| XML DSYM → GSYM | `disa-xml-dsym` | `gsch-symbol-lib` 或 `auto` | `.gsym` |
| JSON DFOO → GFTP | `disa-json-dfoo` | `gftp-footprint` 或 `auto` | `.gftp` |
| XML DFOO → GFTP | `disa-xml-dfoo` | `gftp-footprint` 或 `auto` | `.gftp` |

## 成功判定

必须同时满足以下三项才算成功：

1. 进程退出码为 `0`。
2. 完整读取 stdout 到 EOF，解析为唯一 JSON document，且其中 `"ok":true`、`"exitCode":0`。
3. `--output` 指定的目标文件存在且非空。

stderr 只用于日志，不作为结构化结果。不要等待进程退出后才开始读取 stdout 或 stderr。

| 退出码 | 含义 |
| --- | --- |
| `0` | 成功。 |
| `1` | 解析、校验、语义差异或导出失败。 |
| `2` | 参数错误，例如参数缺失或格式不支持。 |
| `3` | IO、路径、文件不存在或输入大小限制失败。 |
