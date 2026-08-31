---
quick_id: 260831-fls
slug: xml-ast-gsym-gftp-partial-strict
date: 2026-08-31
status: in_progress
phase: quick-260831-fls
plan: index
type: index
wave: 0
depends_on: []
autonomous: true
execution_mode: root_orchestrated_sequence
requirements: [CONV-02, CONV-04, CONV-05, CONV-06, SAFE-03, SAFE-05, SAFE-06, REL-02]
files_modified: []
must_haves:
  truths:
    - "五个子计划按 01 -> 02 -> 03 -> 04 -> 05 串行完成，公开合同只在 05 验证通过后视为交付。"
    - "任意安全、well-formed 且目标族可确定的 XML 默认生成带完整 AST payload 的 GSYM/GFTP；未知语义为 partial，--require-native 原子阻断。"
    - "带受信 payload 的 GSYM/GFTP 可恢复规范化 AST 等价 XML；JSON 仍禁用，sys.dsym 始终只读且不提交。"
  artifacts:
    - path: ".planning/quick/260831-fls-xml-ast-gsym-gftp-partial-strict/260831-fls-01-PLAN.md"
      provides: "通用 XML AST 与 payload codec"
    - path: ".planning/quick/260831-fls-xml-ast-gsym-gftp-partial-strict/260831-fls-02-PLAN.md"
      provides: "DSYM/DFOO native/partial 投影"
    - path: ".planning/quick/260831-fls-xml-ast-gsym-gftp-partial-strict/260831-fls-03-PLAN.md"
      provides: "核心四向路由、恢复与 metrics"
    - path: ".planning/quick/260831-fls-xml-ast-gsym-gftp-partial-strict/260831-fls-04-PLAN.md"
      provides: "CLI flag、stdout schema 与 CLI CTest"
    - path: ".planning/quick/260831-fls-xml-ast-gsym-gftp-partial-strict/260831-fls-05-PLAN.md"
      provides: "发布脚本、文档与根规则收口"
  key_links:
    - from: "260831-fls-01"
      to: "260831-fls-05"
      via: "五个 wave 的显式 depends_on 链"
      pattern: "01 -> 02 -> 03 -> 04 -> 05"
---

# 任意 XML AST 驱动转换：quick umbrella/index

本文件只做索引，不交给 executor 执行。实现拆为五个依赖子交付；共享的 `cpp/CMakeLists.txt`、`cpp/src/converter.cpp` 和核心测试只在后续 wave 再修改，不存在同 wave 冲突。

| Wave | Plan | 目标 | 文件数 |
| --- | --- | --- | ---: |
| 1 | `260831-fls-01` | XML AST 与 property payload codec | 7 |
| 2 | `260831-fls-02` | 已知 native 与未知 partial 安全投影 | 9 |
| 3 | `260831-fls-03` | 核心四向 auto/route、恢复、strict 与 metrics | 8 |
| 4 | `260831-fls-04` | CLI flag、真实 stdout schema 与 CMake CLI tests | 4 |
| 5 | `260831-fls-05` | E2E smoke、release scripts、活动文档、根 AGENTS 合同 | 7 |

## 根协调器派发合同

标准 quick 工作流不会自动识别或调度本 umbrella；根协调器绝不能把 `260831-fls-PLAN.md` 交给 executor，也不得依赖 `index_only` 或 glob 自动发现。根协调器必须显式执行以下五次独立派发，并在每次完成/提交后才派发下一项：

1. executor 读取并执行 `260831-fls-01-PLAN.md`；只提交 Plan 01 代码，不创建 SUMMARY。
2. executor 读取并执行 `260831-fls-02-PLAN.md`；确认依赖 commit 已在 HEAD，只提交 Plan 02 代码，不创建 SUMMARY。
3. executor 读取并执行 `260831-fls-03-PLAN.md`；只提交 Plan 03 代码，不创建 SUMMARY。
4. executor 读取并执行 `260831-fls-04-PLAN.md`；只提交 Plan 04 代码，不创建 SUMMARY。
5. executor 读取并执行 `260831-fls-05-PLAN.md`；完成总验证和最后一个代码/文档 commit 后，创建唯一 `260831-fls-SUMMARY.md`，汇总五个 commit 与全部验证证据，但保持未暂存、未提交。

五次 executor 都在同一根工作区顺序运行，不启用并行或独立 worktree 合并。01-04 不得创建/修改任何 `.planning` 文件；05 仅有上述 SUMMARY 例外。所有 executor 均不得修改其它 planning、复制/修改/暂存 `sys.dsym`，也不得回滚他人提交。05 返回后，根协调器自行执行最终 verifier，更新 STATE，并统一暂存/提交 PLAN/SUMMARY/STATE 等 planning artifacts；这些动作不授权给任何 executor。

SAFE-04 不在 requirements：危险 XML 阻断仍保留，但“缺失引用默认 blocking”被“默认 partial、`--require-native` blocking”明确 supersede，不声称原合同原样满足。

## 总验证（仅 Plan 05 完成后）

1. fresh `/tmp` warnings-as-errors configure/build，完整 CTest，并单独运行 stdout schema test；schema 必须实际拒绝缺少 required `nativeComplete` 及 top-level/metrics 额外字段。
2. 在 `mktemp -d` 中执行 `video_schlib_VCC.xml.dsym --require-native -> GSYM` 与 `BUSPCI.xml.dfoo --require-native -> GFTP` 两条 smoke；两者 exit 0、`nativeComplete=true`、可解析并可恢复 AST 等价 XML。
3. 只读执行 `sys.dsym -> sys.gsym -> XML`，断言 1 Symbol、14 Pin、2 Circle、payload 校验及规范 AST 等价；`git status` 仍显示原始 `?? sys.dsym`。
4. 任意未知 `.dsym/.dfoo` 默认 exit 0/partial，strict exit 1 且不覆盖已有文件；UTF-16LE/BE 的 DOCTYPE/entity/PI、JSON、损坏 payload 均无 artifact。
5. 运行 Linux shell/可用的 PowerShell parser、活动路径大小写不敏感禁用词扫描和 `git diff --check`；真实 Windows/UOS/银河麒麟 smoke 保持 pending，不能用 macOS 代替。

公开合同在 `260831-fls-05` 完成上述总验证前一律视为未交付。
