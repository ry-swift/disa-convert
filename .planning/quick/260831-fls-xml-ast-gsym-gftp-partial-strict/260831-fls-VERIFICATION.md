---
phase: quick-260831-fls
verified: 2026-08-31T07:50:07Z
status: human_needed
score: 24/24 must-haves verified
overrides_applied: 0
re_verification:
  previous_status: gaps_found
  previous_score: 23/24
  gaps_closed:
    - "CMake CLI tests cover four auto directions, partial/strict, JSON, and restore errors without overwriting output."
  gaps_remaining: []
  regressions: []
human_verification:
  - test: "在客户实际 PC 软件中导入、保存/重新导出含 payload 的 GSYM/GFTP，再恢复 XML"
    expected: "私有 property chunks 保留完整，checksum 验证成功，恢复 AST 等价 XML"
    why_human: "本地 S-expression parser 无法证明目标软件不会删除或改写大体积自定义 property"
  - test: "在 Windows、UOS 与银河麒麟目标机执行发布 smoke"
    expected: "两条 --require-native 转换均为 ok=true、nativeComplete=true，且产物非空"
    why_human: "当前 macOS 环境没有 pwsh，且不能替代目标 OS/ABI"
---

# Quick 260831-fls: XML AST 内嵌 GSYM/GFTP 转换验证报告

**目标：** 任意安全、格式正确且目标族可确定的 XML 默认输出带完整 AST payload 的 GSYM/GFTP；无法原生表达时输出 partial，`--require-native` 原子阻断；受信 payload 可恢复 XML，并完成 CLI、schema、文档和 E2E 交付。

**验证时间：** 2026-08-31T07:50:07Z
**状态：** human_needed
**复验：** 是（已关闭自动化缺口）

## 目标达成

### 可观察事实

| # | 事实 | 状态 | 证据 |
| --- | --- | --- | --- |
| 1 | 五个子计划按 01→05 完成后才交付公开合同 | ✓ | 范围 `6b3878f..HEAD` 含 01→05、review fix、`26ad38a` 与 `439f8b8` 的 test closure，最终 fresh/E2E 验证通过。 |
| 2 | 安全且可判族的任意 XML 默认生成带 AST 的 GSYM/GFTP，未知语义为 partial | ✓ | `parse_disa_xml_document` 无 root/schema 预设；E2E 对任意 `unknown.dsym/.dfoo` 验证 exit 0、`nativeComplete=false`、status property。 |
| 3 | 有效 payload 可反向恢复；JSON 禁用且 `sys.dsym` 不跟踪 | ✓ | `restore_xml` 只提取直接 property 并校验；E2E 覆盖 checksum 篡改及 JSON；最终 `git status --short` 仅为 `?? sys.dsym`。 |
| 4 | 通用 parser 接受任意安全单根 XML，不要求 DISA 字段 | ✓ | `disa_xml_document_test` 使用 `x:anything`、命名空间重声明及混合内容；fresh CTest 通过。 |
| 5 | AST 保留 declaration、element、text、CDATA、comment、QName、属性和内容顺序 | ✓ | `DisaXmlNodeType`、有序 `children` 与 canonical round-trip 测试存在并通过。 |
| 6 | UTF-8/UTF-16 转码后安全扫描，危险 XML 被阻断 | ✓ | `decode_source` 后调用 `has_unsafe_construct`；测试覆盖 LE/BE、DOCTYPE/entity/PI、奇数字节与 surrogate。 |
| 7 | AST payload 分块、校验并可恢复规范化等价 XML | ✓ | codec 使用 32 KiB chunk、FNV-1a，1000 棵确定性随机树与篡改负例均通过。 |
| 8 | DSYM/DFOO 业务 projector 仅消费 AST | ✓ | 两个 projector 都持有 `source_ast`；通用 AST 文件没有 Symbol/PadStack 类型表。 |
| 9 | 已识别 DSYM/DFOO 语义仍产生原生目标实体 | ✓ | E2E strict 正向验证 `video_schlib_VCC`、`BUSPCI`；`sys.dsym` 验证 1 symbol、14 pin、2 circle。 |
| 10 | 每源 payload 与 partial/status 控制属性不能被源属性伪造 | ✓ | `converter.cpp` 先将 `__disa_converter_` 转义为 `source:`，再追加 controls；contract/edge 测试覆盖。 |
| 11 | auto 精确支持 XML↔GSYM/GFTP 四方向 | ✓ | `auto_output_format_for_input` 与 route matrix 各只允许四条路线；E2E 对两类样例正反向通过。 |
| 12 | partial 默认成功；strict 对单文件/批量原子失败且无 artifact | ✓ | `native_requirement_met` 在写盘前清空 artifact；core/edge、CTest strict sentinel 与 E2E 均通过。 |
| 13 | 缺失或损坏 payload 反向转换不发布 XML | ✓ | `restore_xml` 发出 `LOSSLESS_SOURCE_AST_MISSING/INVALID`；E2E checksum 篡改验证通过。 |
| 14 | JSON 继续拒绝；普通 XML/stdin 必须显式指定族 | ✓ | `detect_input_format` 和 CTest JSON/STDIN 覆盖通过。 |
| 15 | CLI 接受一次 `--require-native` 并传入 core | ✓ | `CliOptions.require_native` 传给 `ConversionRequest`；重复 flag CTest 通过。 |
| 16 | stdout schema 要求 `metrics.nativeComplete` 且拒绝额外字段 | ✓ | schema 的 `required`/`additionalProperties:false` 与真实 schema mutation test 均通过。 |
| 17 | CMake CLI tests 覆盖四条 auto、partial/strict、JSON 与恢复错误 | ✓ | `26ad38a` 新增两条 auto recovery、GSYM 缺失 payload 与 checksum 损坏覆盖；`439f8b8` 再新增 `ROHS.gftp` 缺失 payload CTest。25/25 CTest 通过。 |
| 18 | 单一 E2E smoke 覆盖已知正反向、sys、partial/strict、JSON、损坏 payload、禁用词和 diff | ✓ | `scripts/xml-ast-roundtrip-smoke.sh` 实际用 fresh binary 运行成功。 |
| 19 | Linux/Windows 发布脚本都要求 strict/nativeComplete | ✓ | 两个脚本均包含 `--require-native` 和 `nativeComplete` 断言；Windows 运行仍需目标主机。 |
| 20 | 活动文档说明 partial、strict、四向 auto、payload 限制和制造边界 | ✓ | `README.md`、`cpp/README.md`、`docs/pc端使用指南.md` 与实际 CLI 合同一致。 |
| 21 | 根 AGENTS 只允许受信 payload 的反向恢复 | ✓ | `AGENTS.md` 明确禁止无 payload 通用反向、sidecar 和新格式。 |
| 22 | fresh build、完整 CTest、schema、脚本语法、E2E 与 diff gate 均可运行 | ✓ | `/tmp/disa-fls-verify2.Vxymgd` fresh warnings-as-errors build 后重 configure/build；25/25 CTest、schema test、两项 Bash syntax、E2E、`git diff --check` 均为 0。 |
| 23 | 安全限制和 GFTP 制造边界仍生效 | ✓ | AST 字节/深度/节点/属性限制、payload limits、`gftp_guard_test` 与 strict fallback 全绿。 |
| 24 | 新增实现没有可见 placeholder/TODO stub | ✓ | 唯一 placeholder 是 partial 合同要求的最小 Symbol/Footprint，且由 `nativeComplete=false`、warning 与 strict 门禁约束。 |

**得分：** 24/24

## 交付物与连线

| 交付物 | L1/L2 | L3/L4 数据流 | 状态 |
| --- | --- | --- | --- |
| `cpp/src/disa_xml_document.hpp/.cpp` | 存在、409 行实质 parser | raw bytes → UTF-8 → safety scan → pugixml → 有序 AST | ✓ VERIFIED |
| `cpp/src/disa_xml_payload.cpp` | 存在、345 行实质 codec | AST → S-expression/chunks/checksum → property；property → verified AST | ✓ VERIFIED |
| `cpp/src/disa_xml.cpp`、`disa_footprint_xml.cpp` | 存在、AST projector | `source_ast/native_complete` 传到 converter；未知值走 partial | ✓ VERIFIED |
| `cpp/src/converter.cpp` | 存在、四向 route/strict/reverse | AST → controls → exporter → direct property → extractor → XML | ✓ VERIFIED |
| `cpp/cli/main.cpp`、`core_contract.cpp`、schema test | 存在、无 stub | `--require-native` → request → atomic gate；metrics → JSON → real schema validator | ✓ VERIFIED |
| `scripts/xml-ast-roundtrip-smoke.sh` | 存在、165 行实质 E2E | fresh CLI 实际正反向、partial/strict、payload 篡改及 `sys.dsym` | ✓ VERIFIED |
| `cpp/CMakeLists.txt` CLI CTest | 存在、实质 | GSYM/GFTP→XML auto、两类历史 native 文件缺失 payload、checksum 损坏不发布都由 CTest helper 实际调用 CLI | ✓ VERIFIED |

`gsd-tools verify artifacts` 对五个子计划报告 16/16 artifacts 存在且实质；key-links 报告 11/11 pattern 已接通。复验补充确认新增的 CMake command-level recovery wiring 已实际执行。

## 行为抽查

| 行为 | 命令/证据 | 结果 |
| --- | --- | --- |
| Fresh 构建与完整测试 | fresh `/tmp` configure（warnings-as-errors）→ build → reconfigure after test closures → `ctest` | ✓ 25/25 通过 |
| stdout schema | `ctest -R disa_converter_stdout_schema_tests` | ✓ 1/1 通过 |
| 全部本地 E2E | `scripts/xml-ast-roundtrip-smoke.sh /tmp/.../disa-converter` | ✓ 通过 |
| CLI recovery CTest | `ctest -R 'disa_converter_(gsym_to_xml|gftp_to_xml|restore_missing_payload|restore_missing_gftp_payload)'` | ✓ 4/4 通过 |
| Bash 发布/round-trip 脚本语法 | `bash -n` 两个脚本 | ✓ 通过 |
| 输出差异/工作区 | `git diff --check`; `git status --short` | ✓ clean；仅 `?? sys.dsym` |
| Windows PowerShell 语法 | `pwsh` 检查 | ? 跳过：本机未安装 `pwsh` |

## 需求覆盖

| Requirement | 状态 | 证据 |
| --- | --- | --- |
| CONV-02 | ✓ SATISFIED | XML DSYM→GSYM strict/E2E 通过。 |
| CONV-04 | ✓ SATISFIED | XML DFOO→GFTP strict/E2E 通过。 |
| CONV-05 | ✓ SATISFIED | 四向 auto 的 core route 与 E2E 实测。 |
| CONV-06 | ✓ SATISFIED | 单文件、stdin、同族目录 CTest 通过。 |
| SAFE-03 | ✓ SATISFIED | raw/core/CLI 大小限制与资源上限测试。 |
| SAFE-05 | ✓ SATISFIED | strict 写盘前阻断；sentinel 不被覆盖。 |
| SAFE-06 | ✓ SATISFIED | GFTP guard 保持，未安全投影时回退 partial/strict。 |
| REL-02 | ✓ SATISFIED | schema、CLI、文档、Linux/Windows smoke 合同已同步。 |

`SAFE-04` 未在本 quick 的 requirements 中声明；其“缺失引用必须 blocking”的旧合同已被计划明确以 default partial/strict 取代，故未作为本次未覆盖需求报告。

## 反模式与反证检查

| 检查 | 结论 |
| --- | --- |
| TODO/FIXME/未实现扫描 | 未发现 blocker。 |
| “placeholder”扫描 | 仅 `placeholder_symbol/footprint`，是 partial 合同的安全降级路径，不是渲染/导出 stub。 |
| 测试误导反证 | 旧 21 项列表的 recovery coverage 缺口已由 `26ad38a`/`439f8b8` 关闭；25 项列表包含两条 auto recovery、GSYM 与 GFTP 缺失 payload CTest。 |
| 错误路径 | 新 round-trip helper 同时篡改 checksum 并断言 `LOSSLESS_SOURCE_AST_INVALID`、无 XML output；两种 native 格式缺失 payload 均由独立 CTest 锁定。 |

## 人工验证（不影响上述代码证据，但发布前必需）

### 1. 目标 PC 软件的 payload 保留

**测试：** 在客户实际 PC 软件中导入生成的 `.gsym/.gftp`，保存/重新导出，再用 converter 反向恢复 XML。
**预期：** 私有 `property` chunks 仍完整，checksum 验证成功，恢复 XML 与输入 AST 等价。
**原因：** 本地 S-expression parser 只能验证语法，不能证明目标软件不会删除或改写大体积自定义 property。

### 2. 真实平台发布 smoke

**测试：** 在 Windows、UOS 与银河麒麟目标机执行各自 release smoke；Windows 同时先运行 PowerShell parser。
**预期：** 两条 `--require-native` 转换均为 `ok=true`、`nativeComplete=true` 且产物非空。
**原因：** 当前 macOS 环境没有 `pwsh`，且不能替代目标 OS/ABI 运行。

## 复验结论

自动化 must-haves 已全部关闭：实现、fresh build、本地 E2E、`sys.dsym` 回归及四项 CLI recovery CTest 均通过。状态为 `human_needed`，仅因目标 PC 软件的 property 保留行为与真实 Windows/UOS/银河麒麟平台 smoke 不能在当前主机上程序化验证。

_Verifier: Codex (gsd-verifier)_
