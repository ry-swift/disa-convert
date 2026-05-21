# Release Regression Matrix

## Scope

v2.2 发布矩阵覆盖 Universal Symbol Dialect Toolkit 的核心路径：SDK package boundary、GSch dialect、Web format registry、CLI/PC sidecar contract、DISA 互操作、KiCad schematic 既有能力和安全限制。

## Fixture Matrix

| Fixture | Format | Required Gates |
|---------|--------|----------------|
| `tlp250.kicad_sym` | KiCad native symbol library | SDK auto parse、Symbol IR JSON export、KiCad symbol export、GSch export、DISA XML/JSON export、Web export payload。 |
| `4xxx.kicad_sym` | KiCad native symbol library | DISA extension-preserved semantic round-trip 覆盖 `disa-json-dsym` / `disa-xml-dsym` 到 `kicad-symbol-lib` / `gsch-symbol-lib` 四条路线；发布 gate 的 strict 口径是 supported `SymbolLibraryIR` semantic parity，必须记录 byte、canonical 和 `semanticChangeCount` gate；阻断诊断或语义变化均不允许发布。 |
| `4xxx` | `gsch_symbol_lib` | GSch parse、Symbol IR projection、GSch export、semantic diff smoke、CLI import/convert、no-extension Web upload/paste import、source filename export。 |
| `74xGxx` | `gsch_symbol_lib` | GSch parse、extends/hidden pin coverage、GSch export round-trip、semantic diff smoke、CLI stdin/stdout、PC 文本文件路径导入和 `74xGxx.gsch_symbol_lib` 文本文件导出。 |
| `video_schlib_VCC.xml.dsym` | DISA XML DSYM | DISA XML parse、canonical JSON validation、Symbol IR import、Web DISA import compatibility。 |
| `video_schlib_VCC.json.dsym` | DISA JSON DSYM | DISA JSON import compatibility、Web import blocking diagnostics for invalid JSON。 |
| `MY-STM32/MY-STM32.kicad_sch` | KiCad schematic | SDK schematic parse、Schematic IR JSON export、schematic serializer/security regression、Web build. |

## Command Gates

| Gate | Command |
|------|---------|
| SDK/CLI workspace build | `pnpm run build` |
| Full regression tests | `pnpm run test` |
| PC sidecar real process smoke | `pnpm run pc:sidecar:smoke` |
| DISA supported `SymbolLibraryIR` semantic parity | `pnpm run validate:disa-symbol-roundtrip -- --input 4xxx.kicad_sym --report .planning/validation/disa-symbol-roundtrip-report.json` |
| npm package dry-run boundary | `pnpm run package:pc:dry-run` |
| Web production build + chunk baseline | `pnpm run build:web` |
| CLI smoke | `node apps/cli/dist/cli.js inspect --input tlp250.kicad_sym` |
| Combined release gate | `pnpm run release:matrix` |

## Security Gates

| Entry | Required Guardrail |
|-------|--------------------|
| Web import/export | File accept comes from format registry; import blocking diagnostics must not replace current edit state; download filename is sanitized before Blob download. |
| Browser worker / API SDK | Public SDK returns structured diagnostics and metrics, and package boundary tests prevent Vue、PixiJS、DOM、Node `fs` dependencies leaking into core entrypoints. |
| CLI | `--max-bytes` rejects oversized input before parse; stdout is JSON; stderr is a short diagnostic summary; output paths are explicit user arguments. |
| PC sidecar | Host process must pass argument arrays, not shell strings; CLI never executes commands, URLs or paths embedded in input source. |

## Text Upload Import Export Gates

Phase 21 发布前必须覆盖无扩展名 GSch 文本文件导入和导出：

- Web `accept` 只是 browser hint，真正格式识别必须来自 SDK parse/diagnostics；`4xxx` 和 `74xGxx` no-extension 文件必须通过内容自动识别。
- Web 粘贴导入必须复用同一 parse helper，并在 `blocking diagnostics` 出现时先阻断，再保持当前 `editableIR` 不被替换。
- GSch 原始文本预览只允许 textarea/text binding，`v-html` 禁止用于 GSch text。
- Clipboard 失败必须保留 manual-copy fallback，让用户仍能在 readonly textarea 中手动复制。
- 来源 filename/path segments 必须继续通过已有 sanitize/payload helper 生成 `4xxx.gsch_symbol_lib` 和 `74xGxx.gsch_symbol_lib`。
- PC 端集成必须同时覆盖 stdin/stdout 和文本文件路径：可以从 no-extension `74xGxx` 导入，并导出实际 `74xGxx.gsch_symbol_lib` 文本文件。

## DISA Supported SymbolLibraryIR Semantic Gate

Phase 23 发布前必须把 `4xxx.kicad_sym` 作为 KiCad native source fixture 执行 DISA strict round-trip。这里的 strict 不是字节级或 canonical 文本级无损，而是本项目支持的 `SymbolLibraryIR` semantic parity：

- 输入固定为 `4xxx.kicad_sym`，中间 DISA 格式固定为 `disa-json-dsym` 和 `disa-xml-dsym`。
- 每个 DISA 中间产物必须分别回写为 `kicad-symbol-lib` 和 `gsch-symbol-lib`，共四条路线。
- 语义保持依赖本项目写入的 `KicadSymbolIr` DISA 扩展；第三方纯 DISA 文件只能按 canonical 对象池尽力导入，不承诺恢复 KiCad 专有字段或本项目尚未支持的 `SymbolLibraryIR` 语义。
- 报告必须包含 byte diff、canonical diff、`semanticChangeCount` 和所有 diagnostics；byte/canonical 差异可作为 info 记录，blocking diagnostics 或非零 `semanticChangeCount` 必须阻断发布。
- CLI/PC sidecar smoke 必须证明真实进程可以从 `4xxx.kicad_sym` 输出 per-symbol DISA JSON/XML DSYM 文件集合，例如 `4001.json.dsym` 与 `4001.xml.dsym`。
- 标准命令：`pnpm run validate:disa-symbol-roundtrip -- --input 4xxx.kicad_sym --report .planning/validation/disa-symbol-roundtrip-report.json`。

## Release Decision

A v2.2 release candidate is acceptable only when every command gate passes and the fixture matrix has no blocking diagnostics outside documented unsupported fields.
