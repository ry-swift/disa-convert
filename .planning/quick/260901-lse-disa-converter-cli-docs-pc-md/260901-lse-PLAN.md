---
quick_id: 260901-lse
slug: disa-converter-cli-docs-pc-md
date: 2026-09-01
status: in_progress
phase: quick-260901-lse
plan: 01
type: execute
wave: 1
depends_on: []
autonomous: true
requirements:
  - REL-02
files_modified:
  - docs/pc端使用指南.md
must_haves:
  truths:
    - "PC 用户能从交付包或源码构建定位并启动当前 disa-converter/disa-converter.exe，且不会把内部 core 当成 SDK。"
    - "指南只宣告 XML DSYM→GSYM 与 XML DFOO→GFTP，并准确说明单文件、stdin、同类型目录、auto/显式格式和输出路径行为。"
    - "调用方能按进程退出码与唯一 schemaVersion 2.0 JSON 判定成功，并区分写盘模式的 outputFiles 与 stdout artifact 模式。"
    - "Java 8+ 客户端按现有 ProcessBuilder 示例使用参数数组、并发读取、超时、临时输出和发布步骤，不依赖我方 JAR 或进程内 SDK。"
  artifacts:
    - path: "docs/pc端使用指南.md"
      provides: "与当前 C++20 CLI、交付包和 stdout 2.0 合同一致的简体中文 PC 使用指南"
  key_links:
    - from: "docs/pc端使用指南.md"
      to: "cpp/cli/main.cpp, cpp/cli/input_loader.cpp, cpp/src/formats.cpp, cpp/src/converter.cpp"
      via: "参数默认值、输入发现、目录选择、允许的两条转换路线与输出行为逐项对应"
      pattern: "--input|--input-format|--format|--output|--max-bytes"
    - from: "docs/pc端使用指南.md"
      to: "cpp/src/core_contract.cpp, cpp/contracts/pc-stdout.schema.json"
      via: "schemaVersion 2.0、字段含义与 0/1/2/3 退出码对应"
      pattern: "schemaVersion|exitCode|outputFiles|artifacts"
    - from: "docs/pc端使用指南.md"
      to: "examples/customer-java/ProcessBuilderExample.java"
      via: "Java 调用与安全发布说明指向仓库内可运行示例"
      pattern: "ProcessBuilderExample.java"
---

# 更新 disa-converter PC 端 CLI 使用指南

<objective>
依据当前生产 CLI、CMake、stdout schema、发布脚本和 Java 示例，修正并补齐 `docs/pc端使用指南.md`，让 PC 端使用方仅凭该文件即可正确准备、调用和判定转换结果。

Purpose: 消除指南与当前实现之间的歧义，尤其是目录混合输入、stdout artifact/文件写盘两种输出方式及失败发布边界。
Output: 仅修改一份简体中文 PC 使用指南；不修改生产代码、测试、schema、示例或发布脚本。
</objective>

<execution_context>
@/Users/renyuxiao/.codex/get-shit-done/workflows/execute-plan.md
</execution_context>

<context>
@AGENTS.md
@.planning/STATE.md
@.planning/REQUIREMENTS.md
@README.md
@cpp/README.md
@cpp/CMakeLists.txt
@cpp/CMakePresets.json
@cpp/cmake/DisaConverterDependencies.cmake
@cpp/cli/main.cpp
@cpp/cli/input_loader.cpp
@cpp/cli/artifact_filename.cpp
@cpp/src/formats.cpp
@cpp/src/converter.cpp
@cpp/src/core_contract.cpp
@cpp/contracts/pc-stdout.schema.json
@examples/customer-java/ProcessBuilderExample.java
@scripts/windows-cpp-release-smoke.ps1
@scripts/linux-cpp-release-smoke.sh
@scripts/xml-forward-conversion-smoke.sh
@scripts/verify-forward-corpus.py
@docs/pc端使用指南.md

<fact_sources>
- `cpp/cli/main.cpp` 是命令、flag、默认值、重复/未知参数、写盘与 stdout 行为的第一事实源。
- `cpp/cli/input_loader.cpp` 与 `cpp/src/formats.cpp` 是 stdin、后缀识别、目录筛选、大小限制及受支持输入/输出格式的第一事实源。
- `cpp/src/converter.cpp` 是两条允许路线、单个 DFOO 只能含一个 Footprint、转换失败不发布 artifact 的第一事实源。
- `cpp/src/core_contract.cpp` 与 `cpp/contracts/pc-stdout.schema.json` 是 stdout 2.0 字段和退出码的第一事实源。
- `README.md`、`cpp/CMakePresets.json`、`cpp/CMakeLists.txt` 与依赖 CMake 文件提供源码构建命令及 CMake/C++/依赖前提；发布脚本提供交付包文件布局和目标平台边界。
- `examples/customer-java/ProcessBuilderExample.java` 是 Java 8+ 调用、流读取、超时、临时输出和发布方式的唯一示例源。
</fact_sources>
</context>

<tasks>

<task type="auto">
  <name>任务 1：按当前实现修订 PC 端 CLI 指南并验证合同一致性</name>
  <files>docs/pc端使用指南.md</files>
  <action>
    在现有短指南上做一次聚焦修订，不复制内部架构说明，也不新增产品能力。保留简体中文和可复制命令，按“准备/构建、支持范围、调用示例、参数与输入输出规则、stdout/退出码、Java 接入、目标机验证边界”的顺序组织；源码构建只复用现有 CMake preset/README 命令，并明确默认优先使用交付包中的 `bin/disa-converter.exe` 或 `bin/disa-converter`，不承诺 core SDK/ABI。

    用源码逐项校正以下事实：唯一业务命令是 `convert`，另有 `--help/-h`、`--version`；`--input/-i` 默认 `-`，`--input-format` 与 `--format/-f` 默认 `auto`，`--max-bytes` 默认 32 MiB，而每份 XML 解析上限为 5 MiB。只支持 XML `.xml.dsym`/`.dsym`→`gsch-symbol-lib`/`.gsym` 和 XML `.xml.dfoo`/`.dfoo`→`gftp-footprint`/`.gftp`；普通 `.xml` 与 stdin 必须显式指定输入格式，JSON、GSYM、GFTP 均不可作为输入。示例至少覆盖 Windows 单文件 DSYM、单文件 DFOO 和目录批处理；Linux 命令只体现可执行文件名/执行权限差异，不虚报目标机 release 已通过。

    准确改写目录和输出规则：DSYM 目录合并成一个 GSYM，DFOO 目录每个源文件生成一个 GFTP；`auto` 遇到 DSYM/DFOO 混合目录返回参数错误，而显式 `--input-format` 只选择对应家族并忽略其他普通文件。提供 `--output` 时，单 artifact 写到文件；多 artifact 或目标已是目录时按 artifact 文件名写入目录。省略 `--output` 或传 `-` 时不写文件，完整内容保留在 stdout 的 `artifacts[].content`，`outputFiles` 为空；写盘成功后 `artifacts[].content` 被清空，实际路径进入 `outputFiles`。不要把“转换 blocking 时写盘前失败”扩写成所有 IO 失败都具备 CLI 原子写盘保证；最终文件的原子发布仅按 Java 示例归属于调用方的临时输出流程。

    stdout 章节以 checked-in schema 为准：stdout 必须是唯一 `schemaVersion: "2.0"` JSON document，调用方同时核对进程退出码、JSON `ok` 与 `exitCode`；退出码 0/1/2/3 分别表示成功、解析/投影/导出失败、参数错误、IO/路径/读取上限错误。成功写盘时再校验每个 `outputFiles` 目标存在且非空。Java 章节只引用现有标准库示例，并保留参数数组、stdout/stderr 并发读取、超时、绝对路径、非空临时文件和发布步骤；不引入新 JAR、sidecar、格式、SDK、反向转换或平台安装器。

    修改后先用 `git diff -- docs/pc端使用指南.md` 对照上述第一事实源逐项自查，确认没有改动其他文件、没有触碰 `.gitignore` 或 `sys.dsym`。随后执行项目要求的 fresh build、CTest、stdout schema、前向 smoke 和真实 corpus；所有真实样本输出继续由现有脚本写入临时目录。当前 macOS 只能验证通用合同，不得把它表述为 Windows、UOS 或银河麒麟目标机 release 证据。
  </action>
  <verify>
    <automated>cmake --fresh -S cpp -B cpp/build-260901-lse -DDISA_CONVERTER_CPP_FETCH_DEPS=ON -DDISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON="$(pwd)/cpp/build-260901-k78/_deps/nlohmann_json-src" -DFETCHCONTENT_SOURCE_DIR_PUGIXML="$(pwd)/cpp/build/_deps/pugixml-src" &amp;&amp; cmake --build cpp/build-260901-lse &amp;&amp; ctest --test-dir cpp/build-260901-lse --output-on-failure &amp;&amp; cpp/build-260901-lse/disa_converter_stdout_schema_tests &amp;&amp; scripts/xml-forward-conversion-smoke.sh "$(pwd)/cpp/build-260901-lse/disa-converter" &amp;&amp; python3 scripts/verify-forward-corpus.py --cli "$(pwd)/cpp/build-260901-lse/disa-converter" --repo "$(pwd)" --dsym-root "$(pwd)/../0831" --protected-gsym-root "$(pwd)/../0831-gsym" --dfoo "$(pwd)/BUSPCI.xml.dfoo" &amp;&amp; git diff --check</automated>
  </verify>
  <done>`docs/pc端使用指南.md` 的命令、默认值、格式路线、目录选择、两种输出模式、stdout 2.0、退出码、Java 调用和平台边界均可追溯到当前源文件；全量本机合同门禁通过，且除该指南外无任务内文件改动。</done>
</task>

</tasks>

<threat_model>
## 信任边界

| Boundary | Description |
| --- | --- |
| 用户路径/XML→CLI | 指南中的命令会承载未受信路径和 XML，必须展示独立参数、路径引用和读取上限。 |
| CLI stdout→客户进程 | 客户进程只能把唯一 2.0 JSON、匹配的退出码和非空输出视为成功。 |
| CLI 临时输出→最终文件 | 最终发布由 Java 示例在成功校验后执行，避免把未完成结果直接暴露为正式文件。 |

## STRIDE Threat Register

| Threat ID | Category | Component | Disposition | Mitigation Plan |
| --- | --- | --- | --- | --- |
| T-LSE-01 | T/E | 指南命令行示例 | mitigate | 所有路径独立引用，不用字符串拼接执行；只宣告受支持格式并保留 `--max-bytes` 边界。 |
| T-LSE-02 | S/T | stdout 判定说明 | mitigate | 要求解析唯一 schemaVersion 2.0 document，并交叉核对进程退出码、`ok`、`exitCode`。 |
| T-LSE-03 | T/R | Java 发布说明 | mitigate | 复用现有绝对路径、超时、双流读取、非空临时输出及成功后发布流程，不声称 CLI 对所有 IO 失败提供原子写盘。 |
</threat_model>

<verification>
1. 文档级检查：逐项对照 `<fact_sources>`，特别确认混合目录在 `auto` 与显式输入格式下的差异，以及有/无 `--output` 时 `artifacts[].content`、`outputFiles` 的差异。
2. 工程级检查：任务中的 automated 命令必须使用同一个 fresh warnings-as-errors binary 完成 CTest、stdout schema、前向 smoke、14 个真实 DSYM 和 BUSPCI 验收；真实样本只写临时目录。
3. 边界检查：`scripts/xml-forward-conversion-smoke.sh` 已包含大小写不敏感禁用词扫描和 `git diff --check`；额外确认 `git status --short -- sys.dsym` 仍精确为 `?? sys.dsym`，且未修改 `.gitignore`。
4. 平台声明检查：未在真实 Windows、UOS V20 或银河麒麟 V10 主机运行对应 release smoke 时，指南只写受支持目标与目标机验证要求，不写“已验证通过”。
</verification>

<success_criteria>
- 只修改 `docs/pc端使用指南.md`，无生产代码、schema、示例、脚本、README、`.gitignore` 或硬件资产改动。
- PC 用户可复制指南命令完成受支持的单文件或目录前向转换，并正确选择输入/输出路径。
- stdout 2.0、退出码、文件写盘与 stdout artifact 两种模式的说明与当前实现一致，不含已退役合同。
- Java 调用和平台验证边界与现有示例及 release scripts 一致。
- fresh CMake/CTest、stdout schema、前向 smoke、真实 corpus、禁用词扫描与 `git diff --check` 通过。
</success_criteria>

<source_audit>
| Source | ID | Feature/Requirement | Task | Status | Notes |
| --- | --- | --- | --- | --- | --- |
| GOAL | — | 根据当前 disa-converter CLI 行为更新 PC 指南 | 1 | COVERED | 单文件文档修订，无产品范围扩张。 |
| REQ | REL-02 | 客户指南与 stdout schema、Java 8 示例及发布脚本保持同步 | 1 | COVERED | 只同步指南，不改已经一致的消费者。 |
| RESEARCH | — | Level 0：现有源码、测试和脚本均提供完整事实 | 1 | COVERED | 无新依赖、外部 API 或外部研究。 |
| CONTEXT | — | STATE 公共合同：XML DSYM/DFOO 输入、GSYM/GFTP 输出、stdout 2.0、0/1/2/3 | 1 | COVERED | 无独立 CONTEXT.md 或 D-XX 决策。 |

无未规划来源项。明确排除：生产代码与合同变更、新格式、反向 XML、原理图、IR JSON、Web/API/WASM、进程内 SDK、我方 Java JAR、平台安装器，以及未经真实目标机 smoke 的通过声明。
</source_audit>

<output>
完成后创建 `.planning/quick/260901-lse-disa-converter-cli-docs-pc-md/260901-lse-SUMMARY.md`，记录指南事实来源、实际验证命令与结果、未运行的真实目标机门禁及实现 commit 短 SHA。
</output>
