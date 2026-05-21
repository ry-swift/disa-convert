# PC Integration Contract

## Node / Electron

PC 宿主可以随安装包携带 Node runtime，并通过参数数组调用：

```text
node apps/cli/dist/cli.js inspect --input <path> --max-bytes 10485760
```

stdout 始终是机器可解析 JSON；stderr 只放人类可读摘要。

## Tauri Sidecar

Tauri 可把 `kicad-symbol-toolkit` 作为 sidecar 分发。调用方应传递参数数组，不拼接 shell 字符串，并按 stdout JSON 的 `ok`、`exitCode`、`diagnostics` 判断结果。

## Qt / C++ Process Call

Qt / C++ 宿主应使用 `QProcess` 或等价 API 设置 executable 与 arguments。输入可使用 `--input <path>` 或 stdin `--input -`；输出文件可用 `--output <path>`。

## Exit Codes

- `0`: command succeeded.
- `1`: parser、serializer、validation 或 unsupported export diagnostic。
- `2`: CLI 参数错误。
- `3`: IO、路径或大小限制错误。

## Limits

所有入口必须设置或接受默认 `--max-bytes`，避免大文件或异常输入耗尽 PC 宿主资源。
