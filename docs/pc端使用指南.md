# Windows EXE Java 调用速查

```powershell
disa-converter.exe convert --input "C:\work\input.dsym" --format auto --require-native --output "C:\work\output.gsym"
```

## 参数

| 参数 | 说明 |
| --- | --- |
| `convert` | 唯一转换命令 |
| `--input/-i` | 文件、目录或 `-`（stdin） |
| `--output/-o` | 单文件路径；多 artifact 时为目录 |
| `--input-format` | 默认 `auto`，也可指定 `disa-xml-dsym` 或 `disa-xml-dfoo` |
| `--format/-f` | 默认 `auto`，支持 XML↔GSYM/GFTP 的四条方向 |
| `--require-native` | 要求所有语义可原生表达；partial 时 exit 1 且不写输出 |
| `--max-bytes` | 默认 32 MiB；XML core 仍限制为 5 MiB |

## 格式

| 输入 | 输出 |
| --- | --- |
| `.xml.dsym` / `.dsym` | `.gsym` |
| `.xml.dfoo` / `.dfoo` | `.gftp` |
| 带有效 converter payload 的 `.gsym` | `.xml.dsym` |
| 带有效 converter payload 的 `.gftp` | `.xml.dfoo` |

同类型 DSYM 目录合并为一个 GSYM；同类型 DFOO 目录为每个源文件生成一个 GFTP。目录中混用类型时返回参数错误。

任意安全、格式正确且能由后缀或 `--input-format` 确定族的 XML 都会保存完整 AST。未知语义默认输出 `PARTIAL_NATIVE_PROJECTION`、`nativeComplete=false` 和可恢复 payload；partial GFTP 不能直接用于制造。历史或第三方 GSYM/GFTP 缺少有效 payload 时返回 `LOSSLESS_SOURCE_AST_MISSING`，无法凭空恢复 XML。

## 成功判定

同时满足以下条件才算成功：

1. 进程退出码为 `0`。
2. stdout 完整解析为唯一 JSON document，且 `ok=true`、`exitCode=0`、`metrics.nativeComplete=true`。
3. `outputFiles` 中的目标文件存在且非空。

客户 JAR 应使用 `ProcessBuilder` 参数数组、并发读取 stdout/stderr、设置超时，并在成功后原子发布临时输出。完整标准库示例见 `examples/customer-java/ProcessBuilderExample.java`。
