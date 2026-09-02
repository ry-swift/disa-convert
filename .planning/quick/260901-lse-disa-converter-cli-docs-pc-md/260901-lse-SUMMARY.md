---
phase: quick-260901-lse
plan: "01"
status: complete
subsystem: documentation
tags: [cpp20, cli, xml, stdout-schema, java-processbuilder, pc-release]
requires: []
provides:
  - 与当前 C++20 CLI 和 stdout 2.0 schema 一致的 PC 端使用指南
  - DSYM/DFOO 目录筛选、文件写盘与 stdout artifact 模式说明
  - Java 8+ 进程调用和真实目标机验证边界
affects: [pc-client, release-smoke, java-processbuilder]
tech-stack:
  added: []
  patterns: [external-process-cli, stdout-2.0-cross-check, caller-owned-temporary-publish]
key-files:
  created: []
  modified:
    - docs/pc端使用指南.md
key-decisions:
  - "PC 客户只通过外部 disa-converter 进程接入，不将内部 core 宣告为 SDK/ABI。"
  - "区分 CLI 直接写盘与调用方临时文件发布，不虚报通用 IO 原子性。"
requirements-completed: [REL-02]
duration: 9min
completed: 2026-09-02
---

# Quick 260901-lse：PC 端 CLI 使用指南 Summary

**PC 指南已与当前 XML DSYM→GSYM、XML DFOO→GFTP、stdout 2.0 和 Java 8+ 进程接入合同对齐。**

## Performance

- **Duration:** 9 分钟
- **Started:** 2026-09-02T01:03:08Z
- **Completed:** 2026-09-02T01:11:51Z
- **Tasks:** 1
- **Files modified:** 1

## Accomplishments

- 补齐交付包/源码构建定位、支持路线、Windows 单文件/目录示例和 Linux 执行差异。
- 准确记录混合目录的 `auto`/显式筛选、单/多 artifact 路径判定以及写盘/stdout artifact 两种模式。
- 将成功判定收敛为进程退出码、唯一 stdout 2.0 JSON、`ok`/`exitCode` 和非空产物的交叉校验。
- 明确 Java 调用方负责临时文件发布，以及 macOS 本机验证不能代替 Windows、UOS 或银河麒麟真实目标机 release 证据。

## Fact Sources

- `cpp/cli/main.cpp`、`cpp/cli/input_loader.cpp`、`cpp/src/formats.cpp`、`cpp/src/converter.cpp` - 参数默认值、输入发现、转换路线与输出行为。
- `cpp/src/core_contract.cpp`、`cpp/contracts/pc-stdout.schema.json` - stdout schemaVersion 2.0、字段和 0/1/2/3 退出码。
- `README.md`、`cpp/README.md`、CMake 配置 - CMake/C++/依赖前提与源码构建命令。
- `examples/customer-java/ProcessBuilderExample.java` - Java 8+ 参数数组、双流读取、超时、临时输出和发布流程。
- Windows/Linux release smoke - 交付包布局与真实目标机边界。

## Verification

- **Fresh configure/build:** AppleClang 21，warnings-as-errors 构建成功。
- **CTest:** 19/19 通过。
- **stdout schema:** `disa_converter_stdout_schema_tests` 单独执行通过。
- **Forward smoke:** XML DSYM/DFOO 前向转换、退役输入/参数拒绝、大小写不敏感禁用词和 `git diff --check` 通过。
- **Real corpus:** `verified=14`，DSYM snapshot `73293ce8c82798b02e80d7285fc1015e12111a2e5e024c3bfcebd6cf0b89eb42`，`protectedSnapshot=absent`，BUSPCI metrics `1/120/10`，`sys.dsym=untracked`。输出由脚本写入临时目录。
- **Scope/status:** 实现提交只包含 `docs/pc端使用指南.md`；既有 `.gitignore` 改动和未跟踪 `sys.dsym` 未修改、未入库。

## Task Commits

1. **任务 1：按当前实现修订 PC 端 CLI 指南并验证合同一致性** - `0bebb02`（docs）

PLAN、SUMMARY 和 STATE 由 orchestrator 后续统一处理，本 executor 未提交规划文档，也未更新 ROADMAP 或 STATE。

## Files Created/Modified

- `docs/pc端使用指南.md` - 与当前 CLI、schema、Java 示例和 release 脚本一致的客户指南。
- `.planning/quick/260901-lse-disa-converter-cli-docs-pc-md/260901-lse-SUMMARY.md` - 本次执行证据，保留给 orchestrator 提交。

## Decisions Made

- 正常用户优先使用交付包 `bin/` 中的外置 CLI，源码构建只复用当前 CMake/README 合同。
- 不将 conversion blocking 前置失败扩展为所有 IO 故障下的 CLI 原子写盘保证；最终发布归属 Java 调用方的临时输出流程。

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] 改用完整的 pinned dependency source 完成 fresh build**
- **Found during:** 任务 1 完整门禁配置
- **Issue:** 计划指定的 `cpp/build-260901-k78/_deps/nlohmann_json-src` 只余 Git 元数据，无法创建 pinned dependency target。
- **Fix:** 保留 FetchContent 和固定版本，将 `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` 与 `FETCHCONTENT_SOURCE_DIR_PUGIXML` 指向 `cpp/build/_deps` 中现有完整源码。
- **Files modified:** 无
- **Verification:** fresh warnings-as-errors build 及后续全部门禁通过。

---

**Total deviations:** 1 auto-fixed（1 blocking issue）
**Impact on plan:** 仅解除本地依赖缓存路径阻塞，无源码、依赖版本或产品范围变更。

## Issues Encountered

- 当前 macOS 环境的 `/usr/bin/javac` 无可用 Java Runtime，Java 8+ 编译/运行门禁未验证。
- 未在真实 Windows 10/11、UOS V20 或银河麒麟 V10 桌面主机运行 release smoke；本次 macOS 结果只证明通用合同。

## User Setup Required

None - 无外部服务配置要求。

## Next Phase Readiness

- PC 客户可依据指南接入当前 CLI，下一步是在真实目标机执行发布门禁并在目标 PC 软件中实测导入 GSYM/GFTP。

## Self-Check: PASSED

- 指南和 SUMMARY 文件均存在。
- 指南原子提交 `0bebb02` 可从 Git 历史定位，且只包含 `docs/pc端使用指南.md`。
- PLAN、STATE、ROADMAP、`.gitignore` 和 `sys.dsym` 未被本任务修改或提交。

---
*Quick: 260901-lse*
*Completed: 2026-09-02*
