# DISA Converter

## What This Is

面向 PC 团队交付的 C++17 单向转换 CLI。客户自有 Java 8+ JAR 通过 `ProcessBuilder` 调用六个平台原生可执行文件，本仓库不交付 Java JAR。

## Core Value

以稳定进程合同把 DISA JSON/XML 文件安全转换为 GSYM 或 GFTP，不携带无关格式、反向转换或编辑器能力。

## Public Contract

- **Binary:** `disa-converter` / `disa-converter.exe`
- **Command:** `convert`
- **Meta flags:** `--version`、`--help`
- **Input:** `disa-json-dsym`、`disa-xml-dsym`、`disa-json-dfoo`、`disa-xml-dfoo`、`auto`
- **Output:** `gsch-symbol-lib`、`gftp-footprint`、`auto`
- **Exit codes:** `0` 成功、`1` 解析/转换失败、`2` 参数错误、`3` IO/路径/大小限制错误
- **stdout:** 唯一 JSON document；stderr 只输出人类摘要

## Data Flow

CLI 参数 → 受限文件/stdin/目录输入 → DISA JSON/XML parser → Symbol/Footprint IR → GSYM/GFTP exporter → S-expression 重解析 → 安全写盘 → stdout JSON。

## Constraints

- 只实现 DSYM→GSYM 与 DFOO→GFTP。
- 保留 JSON/XML、单文件、stdin、同类型目录批量和自动识别。
- 外部输入必须经过大小、文件数、XML 安全构造、引用完整性和路径边界检查。
- 不新增反向转换、原理图、IR JSON、lossless、diff、Web/API/WASM、进程内 SDK 或我方 Java JAR。
- 六个平台发布前必须在对应真实目标机运行 release smoke。

---
*Last updated: 2026-08-28 after single-purpose converter re-scope*
