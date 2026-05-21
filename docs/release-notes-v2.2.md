# v2.2 Release Notes: Universal Symbol Dialect Toolkit

## Workspace API

- `parseKicadSdkDocument(source, { format })`：统一解析 KiCad symbol、GSch symbol、KiCad schematic 和 DISA XML DSYM。
- `inspectKicadSdkSource(source, { format })`：返回格式、文档类型、metrics 和 diagnostics。
- `convertKicadSdkDocument(document, target)`：将 SDK 文档转换为 SymbolLibraryIR 或 SchematicIR。
- `exportKicadSdkArtifacts(document, { formats })`：导出 KiCad、GSch、DISA、IR JSON 和 schematic artifacts。
- `kicad-symbol-toolkit`：Node CLI/sidecar bin，支持 `inspect`、`import`、`export`、`convert`、`validate`。

## Supported Formats

| Format ID | Direction | Notes |
|-----------|-----------|-------|
| `kicad-symbol-lib` | import/export | KiCad `.kicad_sym` symbol library。 |
| `gsch-symbol-lib` | import/export | `gsch_symbol_lib` KiCad-like symbol text dialect，当前覆盖 `4xxx`、`74xGxx` fixture 语义。 |
| `kicad-schematic` | import/export | KiCad `.kicad_sch` schematic，沿用 v2.0 schematic pipeline。 |
| `symbol-ir-json` | export | SymbolLibraryIR deterministic JSON projection。 |
| `schematic-ir-json` | export | SchematicIR deterministic JSON projection。 |
| `disa-xml-dsym` | import/export | DISA SymbolPackage XML DSYM。 |
| `disa-json-dsym` | export / Web import compatibility | DISA SymbolPackage JSON DSYM；SDK import 仍优先 XML，Web 保留 JSON DSYM 导入兼容。 |

## Unsupported Or Limited Fields

- 不支持 PCB、footprint、SPICE、ERC replacement 或多人协同。
- GSch export 只承诺受支持的 symbol、property、pin、graphic 语义；无法表达或未来 unknown 字段必须通过 diagnostics 显式暴露，不能静默承诺完整 round-trip。
- DISA 互操作当前以 SymbolPackage XML/JSON DSYM 为边界，不承诺覆盖所有厂商私有字段。
- CLI/sidecar 只处理显式传入的 UTF-8 文本文件或 stdin，不执行输入文件中的外部命令、URL 或路径引用。

## Integration Examples

### Node / Electron

```bash
kicad-symbol-toolkit inspect --input ./tlp250.kicad_sym
kicad-symbol-toolkit export --input ./tlp250.kicad_sym --format gsch-symbol-lib --output ./TLP250.gsch_symbol_lib
```

Electron 主进程可以优先直接调用 npm SDK；需要进程隔离时再 spawn CLI，并解析 stdout JSON。

### Tauri Sidecar

```bash
kicad-symbol-toolkit convert --input ./4xxx --input-format gsch-symbol-lib --format symbol-ir-json --output -
```

Tauri command 层应传数组参数和绝对路径，并设置合适的 `--max-bytes`。

### Qt / C++ Process Call

```bash
kicad-symbol-toolkit validate --input "C:/Designs/My Symbol.kicad_sym"
```

Qt/C++ 宿主应使用 `QProcess` 参数数组，分离 stdout/stderr，按 exit code 判断流程。

## Release Gate

发布前运行：

```bash
pnpm run release:matrix
```

该命令串联 SDK/CLI package build、全量测试、PC sidecar smoke、Web build 和 CLI smoke；PC npm 包边界可通过 `pnpm run package:pc:dry-run` 单独校验。
