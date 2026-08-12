# 六平台原生 C++ CLI

## 目标

本仓库只生产 KiCad/GSch/DISA 文件导出与转换 CLI。客户按目标系统和 CPU 架构接收原生二进制，并在自己的 Java 8+ JAR 中通过 `ProcessBuilder` 调用；本仓库不再生产、发布或维护 Java JAR。

KiCad S-expression CST、typed AST 和 Domain IR 是语义真相。Web、API、Node、TypeScript package、WASM、C ABI 和我方 Java 适配层均不在生产路径中。

## 交付平台

| 系统 | 架构 | 归档 |
| --- | --- | --- |
| Windows | x86_64 | `kicad-symbol-toolkit-0.1.0-windows-x86_64.zip` |
| Windows | ARM64 | `kicad-symbol-toolkit-0.1.0-windows-arm64.zip` |
| UOS V20 桌面版 | x86_64 | `kicad-symbol-toolkit-0.1.0-uos-v20-x86_64.tar.gz` |
| UOS V20 桌面版 | ARM64 | `kicad-symbol-toolkit-0.1.0-uos-v20-arm64.tar.gz` |
| 银河麒麟 V10 桌面版 | x86_64 | `kicad-symbol-toolkit-0.1.0-kylin-v10-x86_64.tar.gz` |
| 银河麒麟 V10 桌面版 | ARM64 | `kicad-symbol-toolkit-0.1.0-kylin-v10-arm64.tar.gz` |

每个归档的结构固定如下；`SHA256SUMS` 覆盖清单中除自身外的全部文件，归档旁另有 `.sha256` sidecar：

```text
bin/kicad-symbol-toolkit(.exe)
contracts/pc-stdout.schema.json
docs/客户接入指南.md
docs/ProcessBuilderExample.java
THIRD-PARTY-NOTICES.txt
SHA256SUMS
```

六个平台必须分别在匹配的真实目标机完成 build、CTest、格式/路径/失败保护 smoke、架构/依赖审计和解包复跑，未运行时状态只能是 pending。Windows x64 只接受 Windows 10/11 客户端，Windows ARM64 只接受 Windows 11 客户端，Windows Server 不产生发布证据。

## 目录职责

| 目录/文件 | 职责 |
| --- | --- |
| `cpp/` | C++20/CMake CLI、解析/IR/导出实现、CTest 和依赖 NOTICE。 |
| `cpp/cli/` | 参数数组、输入加载、stdout JSON 和退出码合同。 |
| `cpp/include/kicad_interop/` | CLI 内部公共头；不承诺 SDK/ABI。 |
| `cpp/contracts/` | PC stdout JSON schema。 |
| `scripts/windows-cpp-release-smoke.ps1` | Windows x64/ARM64 原生发布门禁。 |
| `scripts/windows-x86_64-cross-package.sh` | 使用 MinGW-w64 生成带 `cross-build` 标识的 Windows x86_64 预览包；不能替代 Windows 真机门禁。 |
| `scripts/linux-cpp-release-smoke.sh` | UOS V20/麒麟 V10 x86_64/ARM64 原生发布门禁。 |
| `examples/customer-java/` | 客户自有 JAR 的 Java 8+ 标准库调用示例。 |
| 根目录 fixtures | 冻结的 KiCad、GSch、DISA 和 DFOO 输入样例。 |
| `.planning/` | GSD 决策和历史记录，不是生产代码。 |

## 数据流与边界

```text
customer process API -> native CLI args / input loader
  -> format registry -> parser -> CST / typed AST / Domain IR
  -> command pipeline -> domain exporter / diagnostics
  -> stdout JSON + optional output files
```

- 生产入口只有 CMake target `kicad-symbol-toolkit` 构建出的进程级 CLI。
- 客户必须传 executable + argument array，不能拼 shell 字符串。
- stdout 只承载 `schemaVersion: "1.0"` 机器 JSON；stderr 只承载日志摘要。
- exit code `0/1/2/3` 分别表示成功、格式/语义失败、参数失败和 IO/路径/大小限制失败。
- `--version` 的 `document.os` / `document.arch` 用于客户 JAR 启动自检。
- C++ core 仅供 CLI 和 C++ 测试复用，不是稳定二进制接口。

客户 Java 参考实现见 `examples/customer-java/ProcessBuilderExample.java`，完整格式、线程、日志、UTF-8/空格路径、故障信息和发布门禁见 `docs/pc端使用指南.md`。

## 本机构建

默认构建要求已安装 `nlohmann_json 3.12.0` 和 `pugixml 1.15`：

```bash
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF
cmake --build cpp/build
ctest --test-dir cpp/build --output-on-failure
```

干净环境可显式拉取固定版本依赖：

```bash
cmake --preset cpp-fetch-deps
cmake --build --preset cpp-fetch-deps
ctest --preset cpp-fetch-deps
```

macOS ARM64 仅作为开发主机验证，不产生六平台中的任何 pass 证据。

需要在非 Windows 开发机先生成 Windows x86_64 预览包时，先安装 MinGW-w64，再运行：

```bash
brew install mingw-w64 # macOS，仅首次需要
scripts/windows-x86_64-cross-package.sh
```

输出位于 `dist-cpp/`，文件名包含 `cross-build`，并随包提供 `CROSS-BUILD-NOTICE.txt`。该产物只完成 PE/依赖/归档静态检查；生产发布仍必须在真实 Windows x64 客户端运行 `scripts/windows-cpp-release-smoke.ps1 -Arch x64 -FetchDeps`。
