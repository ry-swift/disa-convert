---
gsd_state_version: 1.0
milestone: disa-converter
status: human_needed
last_updated: "2026-08-31T08:05:00Z"
---

# Project State

## Current Position

- 安全、格式正确且目标族可确定的 XML 以完整 AST 内嵌至 GSYM/GFTP property；未知语义默认 partial，`--require-native` 原子阻断。
- 支持带有效载荷的 GSYM/GFTP 反向恢复 XML；macOS ARM64 fresh warnings-as-errors、25/25 CTest、双向 E2E 与客户 `sys.dsym`（1 Symbol/14 Pin/2 Circle）已通过。
- 真实 PC 软件的大 property 保留，以及 Windows/UOS/银河麒麟发布 smoke 仍待人工验证。

## Public Contract

- Binary: `disa-converter`
- Command: `convert`
- Inputs: XML DSYM、XML DFOO；带受信 AST property 的 GSYM、GFTP
- Outputs: GSYM、GFTP；可恢复的 XML DSYM、XML DFOO
- stdout: schemaVersion 1.0 JSON
- Native gate: `--require-native`
- Exit codes: 0/1/2/3

### Quick Tasks Completed

| # | Description | Date | Commit | Directory |
|---|-------------|------|--------|-----------|
| 260828-nli | 收缩为 DISA 到 GSYM/GFTP 单向转换器 | 2026-08-28 | b930b4d | [260828-nli-disa-gsym-gftp](./quick/260828-nli-disa-gsym-gftp/) |
| 260831-d79 | 重构 XML DISA 完整对象树并下线 JSON 输入 | 2026-08-31 | e68f0c1 | [260831-d79-xml-disa-json](./quick/260831-d79-xml-disa-json/) |
| 260831-fls | 任意安全 XML AST 内嵌 GSYM/GFTP，支持 partial/strict 与受信恢复 | 2026-08-31 | 439f8b8 | [260831-fls-xml-ast-gsym-gftp-partial-strict](./quick/260831-fls-xml-ast-gsym-gftp-partial-strict/) |

### Blockers/Concerns

- 目标 PC 软件必须实测导入、保存/重新导出后仍完整保留 AST property chunks。
- Windows、UOS、银河麒麟不能用 macOS 开发证据代替真实目标机验证。
- 历史规划资料只用于追溯，不得重新进入活动构建或发布路径。

## Session Continuity

Last activity: 2026-08-31 - Completed quick task 260831-fls: XML AST GSYM/GFTP partial/strict conversion and trusted recovery
