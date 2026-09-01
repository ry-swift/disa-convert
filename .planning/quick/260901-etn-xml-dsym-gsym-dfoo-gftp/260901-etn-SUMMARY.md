---
phase: quick-260901-etn
plan: 01
subsystem: conversion
tags: [cpp20, xml, gsym, gftp, cmake, ctest]
requires:
  - phase: quick-260831-fls
    provides: XML 安全 AST parser、原生投影、partial/strict 与 stdout 1.0 合同
provides:
  - XML DSYM→GSYM 与 XML DFOO→GFTP 两条单向转换
  - 无源 XML payload 的完整与 partial 目标产物
  - 原生输入拒绝、前向 smoke 和只读真实语料验证
affects: [pc-integration, release-smoke, native-format-contract]
tech-stack:
  added: []
  patterns: [input-output capability split, atomic strict gate, temporary-directory corpus verification]
key-files:
  created: [scripts/verify-forward-corpus.py, scripts/xml-forward-conversion-smoke.sh]
  modified: [cpp/src/formats.cpp, cpp/src/converter.cpp, cpp/CMakeLists.txt, README.md, cpp/README.md, docs/pc端使用指南.md, AGENTS.md]
key-decisions:
  - "XML 格式只读、GSYM/GFTP 只写，auto 只解析两条前向路线。"
  - "partial 仅保留 status/warning，不再携带或承诺恢复源 XML。"
patterns-established:
  - "不支持的 GSYM/GFTP 输入在格式检测或参数校验阶段失败，写盘前 artifacts 为空。"
  - "真实语料只写 TemporaryDirectory，并用转换前后快照证明输入与受保护输出目录未变化。"
requirements-completed: [CONV-02, CONV-04, CONV-05, CONV-06, SAFE-01, SAFE-02, SAFE-03, SAFE-04, SAFE-05, SAFE-06, REL-02]
duration: 19min
completed: 2026-09-01
---

# Quick 260901-etn：XML DSYM/DFOO 单向转换收敛总结

**删除 XML AST payload 与反向恢复面，仅保留两条 XML 前向转换，同时维持 partial/strict、stdout 1.0、批处理、命名和前向指标。**

## Performance

- **Duration:** 19 min
- **Started:** 2026-09-01T02:58:56Z
- **Completed:** 2026-09-01T03:17:51Z
- **Tasks:** 3
- **Files modified:** 28（含 4 个计划内删除、STATE 与本 SUMMARY）

## Accomplishments

- 格式描述符按方向拆分：XML DSYM/DFOO 只读，GSYM/GFTP 只写；auto 与显式 route 均只允许两条前向转换。
- 生产树删除 payload codec、`source_ast`、XML 恢复 serializer、反向分派、CMake helper 与恢复专属测试；安全 XML AST parser 和全部限制保持活动。
- 完整与 partial 产物均无已删除 AST marker；partial 继续输出 status/warning、`nativeComplete=false`，strict 继续以 exit 1 原子阻断。
- 新前向 smoke 覆盖已知转换、BUSPCI 指标、原生输入拒绝、partial/strict 与禁用命名；真实语料脚本验证 14 个 DSYM 且只写临时目录。

## RED → GREEN Evidence

- **RED:** 三个 target 在旧生产实现上成功编译后 0/3 通过：contract 报告 `GSYM must not embed the source XML AST.`，edge 报告 partial 仍含 AST 数据，stdout 报告 help 仍声明旧方向。
- **GREEN:** fresh warnings-as-errors build 后 contract、edge、stdout 3/3 通过；任务 2/3 的完整 fresh CTest 为 20/20。
- 回归先提交为 `d4a00cd`，生产实现随后提交为 `ed6b66f`。

## Task Commits

1. **任务 1：以回归测试冻结两条单向路由和无 payload 输出**
   - `d4a00cd` — test：冻结 RED 回归
   - `ed6b66f` — feat：最小生产实现转 GREEN
2. **任务 2：删除 source_ast、payload 模块和反向 CMake 测试**
   - `5267da2` — refactor：删除恢复专属代码和测试
3. **任务 3：重写前向 smoke，同步活动文档与当前状态**
   - `b80232c` — test：前向 smoke、真实语料门禁与活动文档

按协调器约束，PLAN、STATE 与本 SUMMARY 未提交。

## Verification

- fresh CMake：`DISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON` 配置与全量构建成功。
- CTest：20/20 通过；`disa_converter_stdout_schema_tests` 额外直接运行通过，schemaVersion 保持 1.0。
- `scripts/xml-forward-conversion-smoke.sh`：两条 `--require-native` 前向成功；BUSPCI 为 1 footprint / 120 pads / 10 graphics；GSYM/GFTP 的 auto 输入 exit 1、显式输入 exit 2，均不创建或覆盖输出；DSYM/DFOO partial 与 strict 原子性通过。
- `scripts/verify-forward-corpus.py`：14 个 `../0831` DSYM 全部在临时目录转换成功，产物非空、`nativeComplete=true` 且无已删除 marker；BUSPCI 指标为 1/120/10。
- DSYM 快照摘要：`73293ce8c82798b02e80d7285fc1015e12111a2e5e024c3bfcebd6cf0b89eb42`。
- `../0831-gsym` 受保护快照摘要：`70d7c0a86a5079dab196898f3378c333c14859d0439956313d82e02897e264a7`；转换前后 path/mtime_ns/size/SHA-256 一致。
- `git status --short -- sys.dsym` 精确为 `?? sys.dsym`；禁用命名扫描与 `git diff --check` 通过。

## Files Created/Modified

- `cpp/src/formats.cpp`、`cpp/src/converter.cpp` — 两条前向 route、原生输入拒绝、无 payload 的完整/partial 投影。
- `cpp/src/disa_xml.cpp`、`cpp/src/disa_footprint_xml.cpp` — partial 文案只描述目标投影不完整。
- `cpp/src/disa_xml_document.*` — 保留安全解析与 path rebuild，删除恢复 serializer。
- `cpp/CMakeLists.txt` — 删除 payload target 与四条反向/缺失 payload CTest。
- `cpp/tests/conversion_contract_test.cpp`、`cpp/tests/converter_edge_test.cpp`、`cpp/tests/stdout_schema_test.cpp` — 单向合同、无 payload、原生输入拒绝与 help 回归。
- `scripts/xml-forward-conversion-smoke.sh` — 前向 CLI 总门禁。
- `scripts/verify-forward-corpus.py` — 14 样本、BUSPCI、受保护目录和 `sys.dsym` 只读证明。
- `README.md`、`cpp/README.md`、`docs/pc端使用指南.md`、`AGENTS.md` — 单向公共合同与交付门禁。

## Decisions Made

- 严格遵守 D-01～D-11；未增加开关、sidecar、替代 codec、新格式或依赖。
- 保留内部完整 XML AST 模型用于安全解析与语义投影，但不再把 AST 存入 package 或目标 artifact。

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] 兼容本机 Python 3.9 的类型注解求值**
- **Found during:** 任务 3（首次运行真实语料脚本）
- **Issue:** `dict[str, int] | None` 在 Python 3.9.6 导入时求值并抛出 `TypeError`，转换尚未开始。
- **Fix:** 增加标准库 `from __future__ import annotations`，不引入依赖或额外兼容层。
- **Files modified:** `scripts/verify-forward-corpus.py`
- **Verification:** 同一命令随后验证 14 个 DSYM、BUSPCI 1/120/10、两份快照和 `sys.dsym` 状态。
- **Committed in:** `b80232c`

**Total deviations:** 1 auto-fixed（1 blocking）
**Impact on plan:** 仅补齐计划要求脚本在现有 Python 3.9 环境中的可执行性，无范围扩张。

## Issues Encountered

- 首次 RED 构建由 Werror 发现删除恢复用例后遗留的未使用 `count_code` 测试 helper；移除该孤儿 helper 后，三个测试均按预期因旧 payload/四向 help 行为失败。

## Known Stubs

无。`placeholder_symbol` / `placeholder_footprint` 是计划锁定的安全 partial artifact 实现，并已连接真实 parser、diagnostic、status/warning 与 strict 门禁，不是未接线桩。

## User Setup Required

None - 无外部服务配置。

## Next Phase Readiness

- macOS ARM64 自动门禁已齐备，代码可进入真实 PC 软件导入验证。
- Windows、UOS、银河麒麟仍需各自目标机验证，不能由当前 macOS 证据替代。

## Self-Check: PASSED

- 关键生产、门禁、STATE 与 SUMMARY 文件均存在。
- `d4a00cd`、`ed6b66f`、`5267da2`、`b80232c` 均可由 git 解析。
- planning 工作区仅修改当前 `.planning/STATE.md`；本 SUMMARY 保持未提交，PLAN、ROADMAP、REQUIREMENTS 与历史 planning 未改。

---
*Phase: quick-260901-etn*
*Completed: 2026-09-01*
