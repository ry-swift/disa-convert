---
quick_id: 260901-etn
slug: xml-dsym-gsym-dfoo-gftp
date: 2026-09-01
status: in_progress
phase: quick-260901-etn
plan: 01
type: execute
wave: 1
depends_on: []
autonomous: true
requirements:
  - CONV-02
  - CONV-04
  - CONV-05
  - CONV-06
  - SAFE-01
  - SAFE-02
  - SAFE-03
  - SAFE-04
  - SAFE-05
  - SAFE-06
  - REL-02
files_modified:
  - cpp/include/disa_converter/formats.hpp
  - cpp/include/disa_converter/disa.hpp
  - cpp/include/disa_converter/footprint.hpp
  - cpp/src/formats.cpp
  - cpp/src/converter.cpp
  - cpp/src/core_contract.cpp
  - cpp/src/disa_xml.cpp
  - cpp/src/disa_footprint_xml.cpp
  - cpp/src/disa_xml_document.hpp
  - cpp/src/disa_xml_document.cpp
  - cpp/src/disa_xml_payload.hpp
  - cpp/src/disa_xml_payload.cpp
  - cpp/tests/conversion_contract_test.cpp
  - cpp/tests/converter_edge_test.cpp
  - cpp/tests/stdout_schema_test.cpp
  - cpp/tests/disa_xml_document_test.cpp
  - cpp/tests/disa_xml_payload_test.cpp
  - cpp/CMakeLists.txt
  - cpp/cmake/ExpectNativeRoundTrip.cmake
  - scripts/xml-ast-roundtrip-smoke.sh
  - scripts/xml-forward-conversion-smoke.sh
  - scripts/verify-forward-corpus.py
  - README.md
  - cpp/README.md
  - docs/pc端使用指南.md
  - AGENTS.md
  - .planning/STATE.md
must_haves:
  truths:
    - "用户只能执行 XML DSYM→GSYM 与 XML DFOO→GFTP；auto 和显式格式均不能把 GSYM/GFTP 当作输入。"
    - "完整和 partial 的前向产物都不含 __disa_converter_ast_v1__ payload；生产树不存在 payload codec、source_ast 或反向 XML 恢复路径。"
    - "partial 仍输出安全占位 artifact、PARTIAL_NATIVE_PROJECTION、nativeComplete=false、status/warning 属性；--require-native 仍以 exit 1 原子阻断且不覆盖输出。"
    - "stdout schemaVersion 1.0、输出命名、DSYM 合并/DFOO 拆分目录批处理和前向 metrics 保持不变。"
    - "14 个 ../0831 DSYM 只读转换到 mktemp 目录，BUSPCI 仍为 120 pads/10 graphics；../0831-gsym 与未跟踪 sys.dsym 不被修改或入库。"
  artifacts:
    - path: "cpp/src/formats.cpp"
      provides: "两条前向 auto/route 与只读 XML、只写 GSYM/GFTP 格式方向合同"
    - path: "cpp/src/converter.cpp"
      provides: "无 payload/无恢复分派的 DSYM/DFOO 前向转换与 partial/strict 行为"
    - path: "cpp/tests/conversion_contract_test.cpp"
      provides: "无 payload、两条路由、原生输入拒绝、命名与指标回归"
    - path: "scripts/xml-forward-conversion-smoke.sh"
      provides: "两条已知前向、反向拒绝及 partial/strict 原子性的 CLI smoke"
    - path: "scripts/verify-forward-corpus.py"
      provides: "14 个真实 DSYM、BUSPCI 指标和两个外部目录不变性的可执行验证"
    - path: ".planning/STATE.md"
      provides: "当前单向公共合同和剩余真实目标机验证状态"
  key_links:
    - from: "cpp/src/formats.cpp"
      to: "cpp/src/converter.cpp"
      via: "auto_output_format_for_input、is_supported_input_format 和 is_allowed_conversion_route"
      pattern: "disa-xml-dsym.*gsch-symbol-lib|disa-xml-dfoo.*gftp-footprint"
    - from: "cpp/src/disa_xml.cpp"
      to: "cpp/src/disa_xml_document.hpp"
      via: "parser 内局部 DisaXmlDocument 完成安全解析和投影，不再存入结果"
      pattern: "parse_disa_xml_document"
    - from: "cpp/src/converter.cpp"
      to: "SymbolIR/FootprintIR properties"
      via: "仅 partial 追加 __disa_converter_status 与 __disa_converter_warning"
      pattern: "PARTIAL_NATIVE_PROJECTION|__disa_converter_status|__disa_converter_warning"
    - from: "scripts/xml-forward-conversion-smoke.sh"
      to: "disa-converter CLI"
      via: "临时目录内执行前向、拒绝和 strict 不覆盖检查"
      pattern: "--require-native|nativeComplete|schemaVersion"
    - from: "scripts/verify-forward-corpus.py"
      to: "../0831, ../0831-gsym, BUSPCI.xml.dfoo"
      via: "转换前后 SHA-256/stat 快照与 mktemp 前向转换"
      pattern: "sha256|st_mtime_ns|TemporaryDirectory|--require-native"
---

# XML DSYM/DFOO 单向转换收敛计划

<objective>
删除 XML AST payload 及 GSYM/GFTP→XML 恢复面，把生产合同收敛为 DSYM→GSYM、DFOO→GFTP 两条单向转换，同时原样保留 partial/strict、安全边界、stdout 1.0、命名、目录批处理和前向指标。

Purpose: 目标文件只表达实际投影结果，不再携带源 XML 或暴露未承诺的反向能力。
Output: 单向核心与测试、清理后的 CMake、重命名后的前向 smoke、同步后的活动文档和 STATE。
</objective>

<execution_context>
@/Users/renyuxiao/.codex/get-shit-done/workflows/execute-plan.md
</execution_context>

<context>
@.planning/STATE.md
@.planning/ROADMAP.md
@.planning/REQUIREMENTS.md
@AGENTS.md
@README.md
@cpp/README.md
@docs/pc端使用指南.md
@cpp/include/disa_converter/formats.hpp
@cpp/include/disa_converter/disa.hpp
@cpp/include/disa_converter/footprint.hpp
@cpp/src/formats.cpp
@cpp/src/converter.cpp
@cpp/src/disa_xml.cpp
@cpp/src/disa_footprint_xml.cpp
@cpp/src/disa_xml_document.hpp
@cpp/CMakeLists.txt
@cpp/tests/conversion_contract_test.cpp
@cpp/tests/converter_edge_test.cpp
@cpp/tests/stdout_schema_test.cpp
@scripts/xml-ast-roundtrip-smoke.sh

<interfaces>
最终格式方向保持四个 FormatId，但读写能力严格分离：

```cpp
// XML 只读，目标格式只写。
{FormatId::DisaXmlDsym, FormatFamily::Symbol, "disa-xml-dsym", ".xml.dsym", true, false, true}
{FormatId::DisaXmlDfoo, FormatFamily::Footprint, "disa-xml-dfoo", ".xml.dfoo", true, false, true}
{FormatId::GschSymbolLib, FormatFamily::Symbol, "gsch-symbol-lib", ".gsym", false, true, false}
{FormatId::GftpFootprint, FormatFamily::Footprint, "gftp-footprint", ".gftp", false, true, false}
```

`ConversionRequest::require_native`、`ConversionMetrics::native_complete`、`BatchFile`、`Artifact` 和 stdout schema 1.0 均保留；不得改变 CLI 退出码 0/1/2/3。
</interfaces>
</context>

## 锁定决策

- **D-01**：完整 DSYM→GSYM 与 DFOO→GFTP 产物不含 `__disa_converter_ast_v1__`；删除 payload 后 partial 产物也不得携带源 XML AST。
- **D-02**：彻底删除 GSYM/GFTP→XML 分派、payload 编解码模块、恢复专属测试和 CMake helper；不新增开关、sidecar、替代格式或依赖。
- **D-03**：`auto` 只有两条前向路由；auto 或显式 GSYM/GFTP 输入必须明确失败且不产生/覆盖输出。
- **D-04**：partial 保留 `nativeComplete=false`、诊断、status/warning 属性；`--require-native` 继续 exit 1 原子阻断，但任何消息不得声称 XML 已保存、保留或可恢复。
- **D-05**：从 `DisaSymbolPackage`/`DisaFootprintPackage` 删除仅供恢复的 `source_ast`；内部 `DisaXmlDocument` 安全解析和语义投影继续使用。
- **D-06**：stdout schema 1.0、文件命名、stdin、DSYM 目录合并、DFOO 目录逐文件输出、资源限制、安全写盘和前向 metrics 不变。
- **D-07**：删除反向 CMake smoke；将 `xml-ast-roundtrip-smoke.sh` 重命名并精简为 `xml-forward-conversion-smoke.sh`。
- **D-08**：更新 README、C++ README、PC 指南、根 AGENTS 和当前 STATE；不修改 ROADMAP、REQUIREMENTS、旧 quick/phase/milestone 记录。
- **D-09**：测试先行：先让新合同回归在旧实现上出现预期 RED，再改生产代码并转 GREEN。
- **D-10**：fresh Werror build、完整 CTest、stdout schema、14 个 0831 DSYM、BUSPCI 120/10、原生输入拒绝、partial/strict、禁用词和 diff 检查全部通过。
- **D-11**：`sys.dsym` 始终保持原有未跟踪状态；所有 0831 输出只写 `mktemp`，绝不写或替换 `../0831-gsym`。

<tasks>

<task type="auto" tdd="true">
  <name>任务 1：以回归测试冻结两条单向路由和无 payload 输出</name>
  <files>cpp/tests/conversion_contract_test.cpp, cpp/tests/converter_edge_test.cpp, cpp/tests/stdout_schema_test.cpp, cpp/include/disa_converter/formats.hpp, cpp/src/formats.cpp, cpp/src/converter.cpp, cpp/src/core_contract.cpp, cpp/src/disa_xml.cpp, cpp/src/disa_footprint_xml.cpp</files>
  <behavior>
    - 已知 DSYM 和 BUSPCI DFOO 的 auto/显式前向转换成功、文件名和现有对象 metrics 不变，所有 artifact 均不含 payload marker（D-01、D-06）。
    - `auto_output_format_for_input` 只为两个 XML 输入返回 GSYM/GFTP；XML descriptor 只读、GSYM/GFTP descriptor 只写（D-03）。
    - 小型合法 GSYM/GFTP 通过 auto 输入时返回 exit 1 `DISA_FORMAT_DETECTION_FAILED`，显式 `--input-format` 在 CLI 参数层返回 exit 2 `CLI_ARGUMENT_ERROR`；两者无 artifact，预置输出文件不被覆盖（D-03）。
    - arbitrary XML 默认仍成功 partial，只有一个聚合 `PARTIAL_NATIVE_PROJECTION`、`nativeComplete=false`、status/warning 属性且无 payload；strict 仍 exit 1、无 artifact（D-04）。
    - stdout schemaVersion 1.0、字段集合和 `nativeComplete` 布尔值不变；help 只宣告 XML 输入、GSYM/GFTP 输出并继续列出 `--require-native`（D-04、D-06）。
  </behavior>
  <action>
    先修改三份回归测试：把四向矩阵改为两条前向矩阵，把已知输出的 payload 存在断言改为不存在；删除 XML 恢复、checksum、缺失/损坏 payload、恢复命名和 UTF-16 恢复用例；用最小 GSYM/GFTP 文本补上 auto 与显式原生输入拒绝；保留短后缀、stdin、目录批处理、BUSPCI 120 pads/10 graphics、stdout schema 和 strict 原子阻断回归。调整 source control spoof 测试时只覆盖仍存在的 status/warning 控制属性，不把已删除 AST key 当作活动合同。先构建并运行 contract/edge/stdout 三个 target，确认旧实现至少因“产物仍含 payload、四向路由仍开放或 help 仍列 XML 输出”而 RED，并记录失败摘要，再修改生产代码（D-09）。

    最小收敛格式注册表和分派：按 `<interfaces>` 设置 `can_read/can_write`；`auto_output_format_for_input` 与 `is_allowed_conversion_route` 只保留两条前向映射；`detect_input_format` 不再解析 S-expression，遇到 `(` 或 `.gsym/.gftp` 返回明确“不支持原生格式输入”的检测错误；删除失去消费者的 `is_native_format`。`help_result()` 的 input/output 枚举与方向一致，但保留 `--require-native`。

    在 `converter.cpp` 删除 `restore_xml`、直接 property 提取、group suffix、payload codec include/异常分支和原生输入分派。前向投影继续转义源端保留前缀的 status/warning 属性，完整投影不追加控制属性，partial 只追加现有小型 status/warning；保留生成 GSYM/GFTP 后的 S-expression 重解析、metrics 聚合、批处理和 `native_requirement_met`。把 converter、DSYM parser、DFOO parser 的 partial 消息改为“原生目标投影不完整/请检查诊断”，不得出现 preserved/saved/restored/保留/保存/恢复 XML 的含义（D-04）。实现后让最窄测试转 GREEN。
  </action>
  <verify>
    <automated>cmake --fresh -S cpp -B cpp/build-260901-etn -DDISA_CONVERTER_CPP_FETCH_DEPS=ON -DDISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON &amp;&amp; cmake --build cpp/build-260901-etn --target disa_converter_contract_tests disa_converter_edge_tests disa_converter_stdout_schema_tests &amp;&amp; ctest --test-dir cpp/build-260901-etn -R 'disa_converter_(contract|edge|stdout_schema)_tests' --output-on-failure</automated>
  </verify>
  <done>新合同先 RED 后 GREEN；只剩两条前向 route，已知/partial 输出无 payload，GSYM/GFTP 输入不产生 artifact，partial/strict、stdout、命名、批处理和 metrics 回归通过。</done>
</task>

<task type="auto">
  <name>任务 2：删除 source_ast、payload 模块和反向 CMake 测试</name>
  <files>cpp/include/disa_converter/disa.hpp, cpp/include/disa_converter/footprint.hpp, cpp/src/disa_xml.cpp, cpp/src/disa_footprint_xml.cpp, cpp/src/disa_xml_document.hpp, cpp/src/disa_xml_document.cpp, cpp/tests/disa_xml_document_test.cpp, cpp/src/disa_xml_payload.hpp, cpp/src/disa_xml_payload.cpp, cpp/tests/disa_xml_payload_test.cpp, cpp/CMakeLists.txt, cpp/cmake/ExpectNativeRoundTrip.cmake</files>
  <action>
    按 D-05 从两个 package 结构删除 `source_ast`、前置声明和只因此存在的头文件依赖；两个 XML parser 删除赋值，但继续在函数内部持有并消费同一个 `DisaXmlDocument`，不得退回直接 DOM 解析或削弱大小、编码、危险 XML、深度/节点/属性限制。

    删除 `disa_xml_payload.hpp/.cpp` 和 `disa_xml_payload_test.cpp`（D-02）。删除后先用 `rg` 确认 `serialize_disa_xml_document` 与 `disa_xml_canonical_equal` 只剩恢复测试消费者，再从 `disa_xml_document.hpp/.cpp` 及 `disa_xml_document_test.cpp` 移除这两个恢复专属 API/用例；保留解析仍调用的 path rebuild 和 UTF-8/UTF-16 安全解析测试。不要删除整个 XML AST 模型。

    从 `cpp/CMakeLists.txt` 移除 payload source、payload test target、`ExpectNativeRoundTrip.cmake` helper、两条 native round-trip CTest 和两条 missing-payload CTest；删除 `cpp/cmake/ExpectNativeRoundTrip.cmake`。保留两条 XML→GSYM/GFTP CMake smoke、partial/strict、stdin、目录、max-bytes、JSON 拒绝和 stdout schema 测试。不得新增替代 codec、恢复 target 或依赖（D-02、D-07）。
  </action>
  <verify>
    <automated>cmake --fresh -S cpp -B cpp/build-260901-etn -DDISA_CONVERTER_CPP_FETCH_DEPS=ON -DDISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON &amp;&amp; cmake --build cpp/build-260901-etn &amp;&amp; ctest --test-dir cpp/build-260901-etn --output-on-failure &amp;&amp; ! ctest --test-dir cpp/build-260901-etn -N | rg -i 'payload|gsym_to_xml|gftp_to_xml|restore_missing'</automated>
  </verify>
  <done>payload 源码/测试/target、反向 CMake helper/tests、source_ast 与恢复专属 XML serializer 均不存在；内部 XML AST 解析及全部保留 CTest 在 fresh Werror build 中通过。</done>
</task>

<task type="auto">
  <name>任务 3：重写前向 smoke，同步活动文档与当前状态</name>
  <files>scripts/xml-ast-roundtrip-smoke.sh, scripts/xml-forward-conversion-smoke.sh, scripts/verify-forward-corpus.py, README.md, cpp/README.md, docs/pc端使用指南.md, AGENTS.md, .planning/STATE.md</files>
  <action>
    使用 `git mv` 将旧脚本重命名为 `scripts/xml-forward-conversion-smoke.sh`，删除 checksum、XML 恢复、重复 round-trip、corrupt payload 和 `sys.dsym` 逻辑（D-07、D-11）。脚本只在 `mktemp` 下工作并保留最小但完整的 CLI 门禁：两条已知 fixture 使用 `--require-native` 前向成功且 stdout 为 schema 1.0/`nativeComplete=true`，输出非空且无 payload；BUSPCI stdout 仍为 120 pads/10 graphics；生成的 GSYM/GFTP 作为 auto 和显式输入均失败且不写/不覆盖输出；未知 DSYM/DFOO 默认 partial 有 status/warning/no payload，strict exit 1 且预置文件保持 `KEEP`。保留大小写不敏感禁用命名扫描和 `git diff --check`，脚本不得访问 `../0831-gsym`。

    按 D-08 更新四份活动说明：标题、支持表、auto、参数、示例和 partial 文案只描述 XML DSYM→GSYM、XML DFOO→GFTP；明确 GSYM/GFTP 不能作为输入；`--require-native`、目录批处理、成功判定、stdout 1.0、退出码和 partial GFTP 制造警告继续保留。根 `AGENTS.md` 的范围和交付门禁改为单向合同及 `xml-forward-conversion-smoke.sh`，删除 AST property/恢复实测要求。

    更新当前 `.planning/STATE.md` 的 Current Position、Public Contract、Blockers/Concerns 和 Session Continuity：记录单向两路、无 payload、partial/strict 保留以及本次实际 fresh build/CTest 证据；删除“反向恢复”和“PC 软件保留 AST chunks”现状/阻塞。Quick Tasks Completed 增加 `260901-etn` 时填入本次实际实现 commit 短 SHA。除当前 STATE 与本 quick 的 PLAN/SUMMARY 外，不改任何 `.planning` 文件；不得修改 ROADMAP、REQUIREMENTS 或历史 quick/phase/milestone（D-08）。

    新增无第三方依赖的 `scripts/verify-forward-corpus.py`，用 argparse 接收 `--cli`、`--repo`、`--dsym-root`、`--protected-gsym-root` 和 `--dfoo`。脚本在任何转换前建立两份确定性快照：`dsym-root` 下按相对 POSIX 路径排序的 `.xml.dsym` 文件 `(path, size, mtime_ns, sha256)`，以及 `protected-gsym-root` 下所有普通文件的 `(path, size, mtime_ns, sha256)`；严格要求 DSYM 恰为 14 个。所有转换都写入 `tempfile.TemporaryDirectory`：逐个运行 fresh CLI 的 `convert --input SOURCE --format auto --require-native --output TEMP/NN.gsym`，要求 return code 0、stdout 可作为唯一 JSON document 解析、`schemaVersion=="1.0"`、`ok is true`、`exitCode==0`、`metrics.nativeComplete is true`、恰有一个 `outputFiles`、目标非空且不含 payload marker。再用同一 binary 转换 `BUSPCI.xml.dfoo`，除相同断言外要求 `footprintCount==1`、`padCount==120`、`graphicCount==10` 且输出无 payload（D-10）。

    脚本用 `try/finally` 保证即使任一 CLI/JSON/指标断言失败也重新生成两份快照；输入快照至少逐项比较 path 和 SHA-256，`../0831-gsym` 快照逐项比较 path/mtime_ns/size/SHA-256，任一差异都以非零退出。最后在 `--repo` 下运行 `git status --short -- sys.dsym` 并严格要求唯一输出为 `?? sys.dsym`。脚本不得创建、删除、改名或打开写入 `../0831`、`../0831-gsym`、`sys.dsym`；不得把验证结果写回仓库（D-11）。
  </action>
  <verify>
    <automated>cmake --fresh -S cpp -B cpp/build-260901-etn -DDISA_CONVERTER_CPP_FETCH_DEPS=ON -DDISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON &amp;&amp; cmake --build cpp/build-260901-etn &amp;&amp; ctest --test-dir cpp/build-260901-etn --output-on-failure &amp;&amp; cpp/build-260901-etn/disa_converter_stdout_schema_tests &amp;&amp; bash -n scripts/xml-forward-conversion-smoke.sh &amp;&amp; scripts/xml-forward-conversion-smoke.sh "$(pwd)/cpp/build-260901-etn/disa-converter" &amp;&amp; python3 scripts/verify-forward-corpus.py --cli "$(pwd)/cpp/build-260901-etn/disa-converter" --repo "$(pwd)" --dsym-root "$(pwd)/../0831" --protected-gsym-root "$(pwd)/../0831-gsym" --dfoo "$(pwd)/BUSPCI.xml.dfoo" &amp;&amp; git diff --check</automated>
  </verify>
  <done>新前向 smoke、四份活动文档与 STATE 只声明两条单向转换；fresh 总验证通过，14 个真实样本只写临时目录，BUSPCI/反向拒绝/partial/strict/schema/禁用词均通过，0831-gsym 与 sys.dsym 未变化。</done>
</task>

</tasks>

<threat_model>
## 信任边界

| Boundary | Description |
| --- | --- |
| GSYM/GFTP→CLI | 不再受支持的原生输入必须在转换和写盘前明确拒绝。 |
| XML→安全 parser/projector | 外部 XML 仍受编码、危险构造、大小和结构限制，再投影为目标 IR。 |
| partial artifact→制造/发布 | partial 可供检查但不能冒充完整原生语义，strict 必须原子阻断。 |
| 真实样本→临时验收目录 | 0831 输入只读，外部 0831-gsym 不在本任务写权限范围内。 |

## STRIDE Threat Register

| Threat ID | Category | Component | Disposition | Mitigation Plan |
| --- | --- | --- | --- | --- |
| T-ETN-01 | I | `converter.cpp` | mitigate | 删除 payload codec、source_ast 和恢复 serializer；前向 artifact 回归与 smoke 断言 payload marker 不存在。 |
| T-ETN-02 | T/E | `formats.cpp`, CLI | mitigate | 原生输入在 route/format 检测阶段失败，`CliResult.artifacts` 为空，CLI `write_artifacts` 因 `ok=false` 不落盘。 |
| T-ETN-03 | T/D | XML parser | mitigate | 保留 5 MiB core limit、UTF 编码验证、DOCTYPE/entity/额外 PI 拒绝、深度/节点/属性上限和 blocking 时不发布。 |
| T-ETN-04 | R/T | partial/strict | mitigate | 保留 `nativeComplete`、诊断、status/warning；`--require-native` 将 warning 升为 blocking、清空 artifacts，CLI smoke 验证不覆盖。 |
| T-ETN-05 | T | 0831 验收 | mitigate | 输入和 `../0831-gsym` 前后 SHA-256/mtime 比较，输出仅写 `mktemp`；任何断言失败停止。 |
</threat_model>

<verification>
执行代理在任务 3 末尾运行以下完整门禁；不得用现有 `cpp/build` 或历史 `../0831-gsym` 代替证据：

1. 任务 3 的 `<verify><automated>` 自行 `cmake --fresh` 创建 warnings-as-errors binary，运行完整 CTest、stdout schema 和 `xml-forward-conversion-smoke.sh`，不依赖旧 build 证据。
2. 同一 automated 命令直接运行 `scripts/verify-forward-corpus.py`；该脚本负责 14 样本逐个转换、BUSPCI 1/120/10、stdout/payload 校验、输入 SHA-256 复核、`../0831-gsym` path/mtime_ns/size/SHA-256 不变和 `sys.dsym` 未跟踪状态。任一条件不满足即非零退出。
3. 对活动范围执行：

```bash
rg -n 'source_ast|disa_xml_payload|LOSSLESS_SOURCE_AST|ExpectNativeRoundTrip|xml-ast-roundtrip' \
  cpp scripts README.md cpp/README.md docs/pc端使用指南.md AGENTS.md .planning/STATE.md
```

该命令必须零命中；另运行现有大小写不敏感禁用命名扫描、`git diff --check`、`git status --short -- sys.dsym`，最后一项必须仍精确显示 `?? sys.dsym`。测试中如需构造 payload marker，使用拆分字符串，避免把已删除协议标识重新留在活动源码。
</verification>

<success_criteria>
- fresh warnings-as-errors build 与完整 CTest 全绿，stdout schema 仍为 1.0。
- 代码、CMake、CTest 和脚本无反向恢复、payload codec、source_ast 或恢复 serializer；只有两条前向 route。
- 已知、partial 和 14 个真实前向输出均无 payload；BUSPCI 保持 120 pads/10 graphics。
- GSYM/GFTP auto/显式输入明确失败且不产生或覆盖输出；partial/strict 行为原样保留。
- 活动文档与 STATE 一致，历史 planning 不变；`../0831`、`../0831-gsym`、`sys.dsym` 均未变化。
</success_criteria>

<source_audit>
| Source | ID | Feature/Requirement | Task | Status | Notes |
| --- | --- | --- | --- | --- | --- |
| GOAL | — | ROADMAP 只执行 DSYM→GSYM、DFOO→GFTP | 1-3 | COVERED | 核心、门禁和文档共同收敛。 |
| REQ | CONV-02/04/05/06 | 两条 XML 前向、显式/auto、单文件/stdin/目录 | 1,3 | COVERED | 不改变现有批处理语义。 |
| REQ | SAFE-01/02/03/04/05/06 | stdout/退出码/资源/XML/GFTP/原子写盘安全 | 1-3 | COVERED | 删除恢复面但不删除安全测试。 |
| REQ | REL-02 | 指南、schema consumer 和门禁同步 | 1,3 | COVERED | stdout schema 文件本身无需变化。 |
| RESEARCH | — | 无独立 RESEARCH/DISCOVERY；Level 0 | 1-3 | COVERED | 纯删除和复用既有 C++20/CMake/CTest，无新依赖。 |
| CONTEXT | D-01/D-02 | 无 payload，删除恢复/codec/tests | 1,2 | COVERED | 包括死掉 serializer 和 CMake helper。 |
| CONTEXT | D-03/D-04 | 两条 auto，原生输入拒绝，partial/strict 保留 | 1,3 | COVERED | 自动回归和 CLI smoke 双重覆盖。 |
| CONTEXT | D-05/D-06 | source_ast 删除，AST parser/公开合同不回归 | 1,2 | COVERED | 保留内部完整 AST 读取。 |
| CONTEXT | D-07/D-08 | smoke 重命名，活动文档/STATE 更新 | 2,3 | COVERED | 历史 planning 明确排除。 |
| CONTEXT | D-09/D-10/D-11 | TDD、完整验证、外部文件只读 | 1-3 | COVERED | RED→GREEN 证据和哈希快照写入 SUMMARY。 |

无未规划来源项。明确不实施：删除/替代 `--require-native`、递归/一对一目录改造、sidecar、新依赖、外部 `0831-gsym` 替换、`sys.dsym` fixture 化，以及任何历史 planning 改写。
</source_audit>

<output>
执行完成后创建 `.planning/quick/260901-etn-xml-dsym-gsym-dfoo-gftp/260901-etn-SUMMARY.md`，记录 RED→GREEN、实现 commit、fresh CTest 数量、14 样本/BUSPCI/反向拒绝/partial-strict/扫描证据及外部目录未变化哈希；不得把 `sys.dsym` 或仓库外 GSYM 纳入提交。
</output>
