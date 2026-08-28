# Roadmap: DISA Converter

## Goal

交付 Windows、UOS V20 和银河麒麟 V10 的 x86_64/ARM64 原生 `disa-converter`，只执行 DSYM→GSYM 与 DFOO→GFTP。

## Active Work

| Phase | Status | Goal |
| --- | --- | --- |
| Converter scope reduction | In Progress | 删除非目标模块，冻结单向转换合同并更新发布门禁 |
| Six-platform validation | Pending | 在六个真实目标机完成格式、路径、失败保护、架构和依赖 smoke |

## Success Criteria

- 四种输入分别产生正确的 `.gsym` 或 `.gftp`。
- 单文件、stdin 和同类型目录批量通过。
- stdout schema、退出码、安全写盘和 Java 8 示例通过。
- 活动交付树和生成物通过禁用命名零命中门禁。
- Windows/UOS/银河麒麟六个平台分别留下真实目标机验证报告。

## Historical Records

旧里程碑与阶段资料保留在 `.planning/milestones/` 和 `.planning/phases/`，不参与活动构建、测试或发布。
