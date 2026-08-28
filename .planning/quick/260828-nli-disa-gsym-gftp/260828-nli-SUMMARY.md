---
quick_id: 260828-nli
status: complete
date: 2026-08-28
code_commit: b930b4d
---

# DISA 到 GSYM/GFTP 单向转换器瘦身总结

## 完成内容

- 生产目标和二进制统一为 `disa-converter`。
- 仅保留 JSON/XML DSYM→GSYM、JSON/XML DFOO→GFTP。
- 保留单文件、stdin、同类型目录批量、auto、大小/文件数限制、安全写盘和结构化诊断。
- 删除原理图、反向转换、IR JSON、diff、lossless、compare-source、多 adapter 模板及对应测试。
- stdout schema、Java 8 示例、客户指南和六平台发布脚本已同步。

## 验证

- fresh Release build：通过，warnings-as-errors。
- CTest：13/13 通过。
- 四种输入的进程级转换：通过。
- Java 17 编译器以 `--release 8` 编译并实调 CLI：通过。
- 活动源码、文件名、stdout、GSYM、GFTP 禁用命名扫描：零命中。
- 手写 C++ 文件：均不超过 400 行。
- `git diff --check`：通过。

## 剩余事项

- Windows、UOS V20、银河麒麟 V10 的 x86_64/ARM64 真实目标机 release smoke 仍需分别执行。
