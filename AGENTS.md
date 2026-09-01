# DISA Converter 项目规则

## 项目范围

- 生产入口是 C++20 CLI `disa-converter`。
- 输入只允许 XML DSYM/DFOO；JSON、GSYM 和 GFTP 均不支持作为输入。
- 输出只允许 GSYM (`gsch-symbol-lib`) 与 GFTP (`gftp-footprint`)。
- 不增加 sidecar、新格式、反向 XML、原理图、IR JSON、Web/API/WASM、进程内 SDK 或我方 Java JAR。

## 结构

- `cpp/include/disa_converter/`：内部公共头，不承诺 SDK/ABI。
- `cpp/src/`：DISA parser、通用 IR、GSYM/GFTP exporter、转换合同。
- `cpp/cli/`：参数、受限输入、安全写盘和 stdout JSON。
- `cpp/tests/`：只覆盖活动转换链路和安全边界。

## 工作流

- 文件变更前使用 `$gsd-quick`、`$gsd-debug` 或 `$gsd-execute-phase`。
- 遵循最小必要变更、中文注释、单文件默认不超过 400 行。
- 交付前运行 fresh CMake build、CTest、stdout schema、`scripts/xml-forward-conversion-smoke.sh`、14 个真实 DSYM/BUSPCI 前向验收、大小写不敏感禁用词扫描和 `git diff --check`。
- 未跟踪 `sys.dsym` 与非交付硬件资产不得修改或入库；真实样本输出只能写入临时目录。

## 测试文件 Git 规则

测试源码、夹具和测试产物是否允许入库只由 `.gitignore` 决定；禁止强制加入被忽略的测试文件。
