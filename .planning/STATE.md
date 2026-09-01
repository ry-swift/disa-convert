---
gsd_state_version: 1.0
milestone: disa-converter
status: human_needed
last_updated: "2026-09-01T05:15:23Z"
---

# Project State

## Current Position

- 生产合同只保留 XML DSYM→GSYM 与 XML DFOO→GFTP；GSYM/GFTP 作为 auto 或显式输入均在写盘前拒绝。
- 完整与 partial 目标均不携带源 XML payload；partial 继续报告 `nativeComplete=false`、status/warning，`--require-native` 继续原子阻断。
- macOS ARM64 fresh warnings-as-errors、20/20 CTest、前向 smoke、14 个真实 DSYM 与 BUSPCI 1/120/10 已通过；输入、`../0831-gsym` 和未跟踪 `sys.dsym` 未变化。

## Public Contract

- Binary: `disa-converter`
- Command: `convert`
- Inputs: XML DSYM、XML DFOO
- Outputs: GSYM、GFTP
- stdout: schemaVersion 1.0 JSON
- Native gate: `--require-native`
- Exit codes: 0/1/2/3

### Quick Tasks Completed

| # | Description | Date | Commit | Status | Directory |
|---|-------------|------|--------|--------|-----------|
| 260828-nli | 收缩为 DISA 到 GSYM/GFTP 单向转换器 | 2026-08-28 | b930b4d |  | [260828-nli-disa-gsym-gftp](./quick/260828-nli-disa-gsym-gftp/) |
| 260831-d79 | 重构 XML DISA 完整对象树并下线 JSON 输入 | 2026-08-31 | e68f0c1 |  | [260831-d79-xml-disa-json](./quick/260831-d79-xml-disa-json/) |
| 260831-fls | 任意安全 XML AST 内嵌 GSYM/GFTP，支持 partial/strict 与受信恢复 | 2026-08-31 | 439f8b8 |  | [260831-fls-xml-ast-gsym-gftp-partial-strict](./quick/260831-fls-xml-ast-gsym-gftp-partial-strict/) |
| 260901-etn | 收敛为 XML DSYM→GSYM、XML DFOO→GFTP 单向转换 | 2026-09-01 | b80232c | Verified | [260901-etn-xml-dsym-gsym-dfoo-gftp](./quick/260901-etn-xml-dsym-gsym-dfoo-gftp/) |
| 260901-j4h | 将指定目录中的 4 个 XML DSYM 严格合并为单个 GSYM | 2026-09-01 | — | Verified | [260901-j4h-4-xml-dsym-gsym](./quick/260901-j4h-4-xml-dsym-gsym/) |

### Blockers/Concerns

- 目标 PC 软件仍需实测导入 GSYM/GFTP 后的原生对象、属性和制造语义。
- Windows、UOS、银河麒麟不能用 macOS 开发证据代替真实目标机验证。
- 历史规划资料只用于追溯，不得重新进入活动构建或发布路径。

## Session Continuity

Last activity: 2026-09-01 - Completed quick task 260901-j4h: merged 4 XML DSYM files into one verified GSYM
