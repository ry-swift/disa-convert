---
quick_id: 260828-nli
status: in_progress
date: 2026-08-28
---

# DISA 到 GSYM/GFTP 单向转换器瘦身

## 目标

将活动交付树收缩为 `disa-converter`：仅支持 JSON/XML DSYM 转 GSYM、JSON/XML DFOO 转 GFTP，保留单文件、stdin、同类型目录批量、自动识别、大小限制、安全写盘和精简 stdout JSON 合同。

## 任务

### 1. 固化新合同

- **files:** `cpp/tests/`、`cpp/CMakeLists.txt`
- **action:** 先建立转换器、格式表、GSYM/GFTP 输出和 CLI 合同测试；新测试只引用 `disa_converter` API 和新二进制名。
- **verify:** 新测试因新 API 尚不存在而构建失败，失败原因与预期一致。
- **done:** 测试明确覆盖四条转换路线、批处理、错误格式组合、禁用字段不传播及精简 stdout。

### 2. 删除式实现单向转换核心

- **files:** `cpp/include/`、`cpp/src/`、`cpp/cli/`、`cpp/cmake/`、`cpp/CMakePresets.json`
- **action:** 重命名为 `disa_converter`，保留 DISA JSON/XML 解析、通用 IR、GSYM/GFTP S-expression 输出和安全边界；删除原理图、原生格式、反向导出、IR JSON、diff、lossless、compare-source 和多 adapter 模板。
- **verify:** 新 C++ 单元/集成测试和四条 CLI 转换通过。
- **done:** 生产构建只含目标链路，输出与活动源码均不含禁用命名。

### 3. 收敛交付与证据

- **files:** `scripts/`、`docs/`、`examples/`、`README.md`、`AGENTS.md`、当前 GSD 状态文件
- **action:** 更新二进制、归档、Java 示例、客户指南、发布 smoke 和项目说明；旧样例退出构建/测试/打包但不物理删除非交付资产。
- **verify:** fresh configure/build/CTest、shell 语法、四路线 smoke、零命中扫描和 `git diff --check` 全部通过。
- **done:** 活动交付树与生成归档均只暴露 `disa-converter` 和两条单向转换能力。
