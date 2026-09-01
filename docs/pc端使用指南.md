# Windows EXE Java 调用速查

```powershell
disa-converter.exe convert --input "C:\work\input.dsym" --format auto --output "C:\work\output.gsym"
```

## 参数

| 参数 | 说明 |
| --- | --- |
| `convert` | 唯一转换命令 |
| `--input/-i` | XML DSYM/DFOO 文件、同类型目录或 `-`（stdin） |
| `--output/-o` | 单文件路径；多 artifact 时为目录 |
| `--input-format` | 默认 `auto`；可显式指定 `disa-xml-dsym` 或 `disa-xml-dfoo` |
| `--format/-f` | 默认 `auto`；可显式指定 `gsch-symbol-lib` 或 `gftp-footprint` |
| `--max-bytes` | CLI 读取上限默认 32 MiB；XML core 仍限制为 5 MiB |

## 格式

| 输入 | 输出 |
| --- | --- |
| `.xml.dsym` / `.dsym` | `.gsym` |
| `.xml.dfoo` / `.dfoo` | `.gftp` |

`auto` 仅支持这两条前向路线，GSYM/GFTP 不能作为输入。同类型 DSYM 目录合并为一个 GSYM；同类型 DFOO 目录为每个源文件生成一个 GFTP；目录中混用类型时返回参数错误。

成功 exit 0 即保证产物完整可用。未知、非法、无法安全表达的语义、单个 DFOO 中多个 Footprint 或导出失败均返回 exit 1，并保留具体 blocking 诊断；失败时既不创建也不覆盖目标，批处理中任一输入失败则整批无输出。

## 成功判定

同时满足以下条件才算成功：

1. 进程退出码为 `0`。
2. stdout 完整解析为唯一 schemaVersion 2.0 JSON document，且 `ok=true`、`exitCode=0`。
3. `outputFiles` 中的目标文件存在且非空。

客户 JAR 应使用 `ProcessBuilder` 参数数组、并发读取 stdout/stderr、设置超时，并在成功后原子发布临时输出。完整标准库示例见 `examples/customer-java/ProcessBuilderExample.java`。
