# DISA Converter 项目规则

## 项目范围

- 生产入口是 C++20 CLI `disa-converter`。
- 输入允许 XML DSYM/DFOO，以及带受信 converter AST payload 的 GSYM/GFTP 恢复 XML；JSON 仍不支持。
- 输出为 GSYM (`gsch-symbol-lib`) 与 GFTP (`gftp-footprint`)，或从受信 payload 恢复的 XML。
- XML AST 必须内嵌到现有 property 节点；不增加 sidecar、新格式、无 payload 的通用反向转换、原理图、IR JSON、Web/API/WASM、进程内 SDK 或我方 Java JAR。

## 结构

- `cpp/include/disa_converter/`：内部公共头，不承诺 SDK/ABI。
- `cpp/src/`：DISA parser、通用 IR、GSYM/GFTP exporter、转换合同。
- `cpp/cli/`：参数、受限输入、安全写盘和 stdout JSON。
- `cpp/tests/`：只覆盖活动转换链路和安全边界。

## 工作流

- 文件变更前使用 `$gsd-quick`、`$gsd-debug` 或 `$gsd-execute-phase`。
- 遵循最小必要变更、中文注释、单文件默认不超过 400 行。
- 交付前运行 fresh CMake build、CTest、stdout schema、两条 `--require-native` XML 转换/恢复 smoke、大小写不敏感禁用词扫描和 `git diff --check`。
- 未跟踪 `sys.dsym` 与非交付硬件资产不得修改或入库。

## 测试文件 Git 规则

测试源码、夹具和测试产物是否允许入库只由 `.gitignore` 决定；禁止强制加入被忽略的测试文件。
