---
quick_id: 260511-hyr
slug: node
status: in_progress
created: 2026-05-11
---

# Node 端解析与前后端职责分离

## Goal

把 KiCad/GSch/DISA 等输入解析、官方格式序列化和 round-trip 校验收口到 Node API。前端只负责文件读取、IR 状态、渲染和下载触发，不再在浏览器中执行 parser、materializer 或本地样例解析。

## Tasks

1. 审阅现有未提交变更，确认 API、前端和测试当前状态。
2. 先补边界/API 行为测试，并验证新增测试在实现前失败。
3. 实现示例 API、前端 API-only 导入导出路径和模块边界约束。
4. 运行相关测试、类型检查和构建，记录验证结果。
