---
gsd_state_version: 1.0
milestone: disa-converter
status: human_needed
last_updated: "2026-09-21"
---

# Project State

## Current Position

- 生产合同只保留 XML DSYM→GSYM 与 XML DFOO→GFTP；GSYM/GFTP 作为 auto 或显式输入均在写盘前拒绝。
- 成功 exit 0 即保证产物完整；未知、非法、无法安全表达的语义、多个 Footprint 或导出失败均以具体 blocking 诊断在写盘前原子失败。
- 2026-09-21：Windows fresh Release build、21/21 CTest、stdout 2.0、前向 smoke、禁用词和 diff 检查通过。标准最小输入2份成功；原14 DSYM因Depth/Purpose等阻断，BUSPCI因BlindBuriedVia阻断，均验证失败不创建/覆盖输出。源文件、保护目录与sys.dsym未改动。
- DISA 4001.11/22/23—2025 标准覆盖清单见 docs/C++项目图解.md 第9节；211项字段、13组枚举、45个根声明均有处理边界，不宣称全部可转换。

## Public Contract

- Binary: `disa-converter`
- Command: `convert`
- Inputs: XML DSYM、XML DFOO
- Outputs: GSYM、GFTP
- stdout: schemaVersion 2.0 JSON
- Completeness: exit 0 即完整，失败不创建或覆盖输出
- Exit codes: 0/1/2/3

### Quick Tasks Completed

| # | Description | Date | Commit | Status | Directory |
|---|-------------|------|--------|--------|-----------|
| 260828-nli | 收缩为 DISA 到 GSYM/GFTP 单向转换器 | 2026-08-28 | b930b4d |  | [260828-nli-disa-gsym-gftp](./quick/260828-nli-disa-gsym-gftp/) |
| 260831-d79 | 重构 XML DISA 完整对象树并下线 JSON 输入 | 2026-08-31 | e68f0c1 |  | [260831-d79-xml-disa-json](./quick/260831-d79-xml-disa-json/) |
| 260831-fls | 任意安全 XML AST 内嵌 GSYM/GFTP，支持 partial/strict 与受信恢复 | 2026-08-31 | 439f8b8 |  | [260831-fls-xml-ast-gsym-gftp-partial-strict](./quick/260831-fls-xml-ast-gsym-gftp-partial-strict/) |
| 260901-etn | 收敛为 XML DSYM→GSYM、XML DFOO→GFTP 单向转换 | 2026-09-01 | b80232c | Verified | [260901-etn-xml-dsym-gsym-dfoo-gftp](./quick/260901-etn-xml-dsym-gsym-dfoo-gftp/) |
| 260901-j4h | 将指定目录中的 4 个 XML DSYM 严格合并为单个 GSYM | 2026-09-01 | — | Verified | [260901-j4h-4-xml-dsym-gsym](./quick/260901-j4h-4-xml-dsym-gsym/) |
| 260901-k78 | 删除完整性双模式并升级 stdout 2.0 | 2026-09-01 | 8443a65 | Verified | [260901-k78-cli-require-native-stdout-nativecomplete](./quick/260901-k78-cli-require-native-stdout-nativecomplete/) |
| 260901-lse | 根据当前 disa-converter CLI 行为更新 PC 端使用指南 | 2026-09-02 | 0bebb02 |  | [260901-lse-disa-converter-cli-docs-pc-md](./quick/260901-lse-disa-converter-cli-docs-pc-md/) |
| 260915-eo2 | 交付 4 页精简 Word 设计说明，含架构和两张转换流程图 | 2026-09-15 | 本地交付 | 文档已验收；样本脚本状态断言不符，转换补验通过 | [260915-eo2-disa-converter-word-4-5](./quick/260915-eo2-disa-converter-word-4-5/) |
| 260915-ffl | 内部 C++ 团队源码图解：六图、真实调用实验与阅读路线 | 2026-09-15 | 13ff8c6 | 图示与示例已验收；19 项测试和样本补验通过，历史状态断言仍不符 | [260915-ffl-c](./quick/260915-ffl-c/) |
| 260915-nms | 兼容 DSYM 非圆形椭圆，误差不超过 0.001 mm | 2026-09-15 | b1e163b | 20 项 CTest、TT、14 DSYM/BUSPCI 补验通过；目标端显示待验 | [260915-nms-dsym-ellipse-compat](./quick/260915-nms-dsym-ellipse-compat/) |
| 260921-fgv | DISA 2025 标准覆盖、共用几何与明确语义阻断 | 2026-09-21 | e617f29 | 21项CTest、smoke通过；历史14+BUSPCI拒绝且不写盘；目标导入待验 | [260921-fgv-disa-2025](./quick/260921-fgv-disa-2025/) |

### Blockers/Concerns

- 2026-09-21 标准改造收紧了历史成功范围，原14 DSYM/BUSPCI现在明确阻断，不能沿用此前的成功率。GCC 16 既有聚合初始化警告仍仅本地豁免；sys.dsym过时断言已改为前后状态/哈希不变。

- 目标 PC 软件仍需实测导入 GSYM/GFTP 后的原生对象、属性和制造语义。
- Windows、UOS、银河麒麟不能用 macOS 开发证据代替真实目标机验证。
- 历史规划资料只用于追溯，不得重新进入活动构建或发布路径。

## Session Continuity

Last activity: 2026-09-21 - 完成 quick task 260921-fgv，代码提交 e617f29：标准覆盖、共用几何、制造语义阻断与21项测试通过；目标编辑器导入和未支持表达继续待验。
