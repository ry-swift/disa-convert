# Phase 29: Schematic Export Matrix - Patterns

**Mapped:** 2026-06-02
**Source:** `29-RESEARCH.md`, `29-VALIDATION.md`, current `cpp/` implementation, and TypeScript schematic oracle.

## Scope Summary

Phase 29 should mirror the completed Phase 28 symbol route, but keep schematic behavior in dedicated modules. The intended data flow is:

```text
bounded CLI input
  -> parse_s_expr_document
  -> parse_kicad_schematic
  -> to_schematic_ir
  -> export_schematic_artifacts / run_schematic_command
  -> result_to_json + write_artifacts
```

Native `.kicad_sch` export must prefer the original root `source_text` and reparse generated content before returning an artifact. `schematic-ir-json` must be a whitelist projection and must not leak `source_text`, `sourceText`, `span`, `unknownEntries`, or raw CST.

## File Pattern Map

| Phase 29 File | Role | Closest Analog | Pattern To Reuse |
|---------------|------|----------------|------------------|
| `cpp/include/kicad_interop/schematic.hpp` | Schematic AST/IR DTOs and exported functions. | `cpp/include/kicad_interop/symbol.hpp` | Keep source-preserving AST structs separate from flattened IR structs; retain `UnknownKiCadEntry` and `SymbolSourceRef`-style source refs for unknown/future KiCad nodes. |
| `cpp/src/schematic_parser.cpp` | `SExprDocument` to typed `KicadSchematicAst`. | `cpp/src/symbol_parser.cpp`; TS `packages/kicad-schematic/src/schematic-parser.ts` | Parse root metadata, embedded `lib_symbols`, symbol instances, connectivity nodes, labels, sheets, and `sheet_instances`; collect unknown entries by known-head sets. |
| `cpp/src/schematic_ir.cpp` | Typed AST to `SchematicIR`. | `cpp/src/symbol_ir.cpp`; TS `schematic-ir.ts` | Generate stable IDs from UUID first, index fallback second; map embedded `lib_symbols` through `to_symbol_library_ir`. |
| `cpp/src/schematic_json.cpp` | `schematic-ir-json` whitelist writer. | `cpp/src/symbol_json.cpp`; TS `schematic-json.ts` | Use explicit `JsonWriter` fields only; write arrays for all schematic collections; negative-test parser-internal leaks. |
| `cpp/src/schematic_exporter.cpp` | `kicad-schematic` and `schematic-ir-json` artifacts. | `cpp/src/symbol_exporter.cpp`; TS `schematic-serializer.ts` | Use source-preserving native export when the root is `kicad_sch`; reparse output; return blocking diagnostics for unsupported target formats. |
| `cpp/src/schematic_command.cpp` | CLI semantic route and diagnostics. | `cpp/src/symbol_command.cpp` | Parse input once, set metrics, support `import`, `export`, `convert`; classify parse/export/semantic diagnostics before artifact writing. |
| `cpp/src/core_contract.cpp` | Inspect metrics integration only. | Current `inspect_source` symbol branch | Add schematic metrics after typed parse, but keep business logic in `schematic_command.cpp`. |
| `cpp/cli/main.cpp` | Route schematic commands to C++ schematic command. | Existing symbol branch in `run_command` | Replace Phase 26 scaffold artifact for `kicad-schematic` and `schematic-ir-json`; keep IO/output handling unchanged. |
| `cpp/CMakeLists.txt` | Build/test registration. | Existing symbol/disa source and test registration | Add schematic sources, unit test executables, fixture paths, and process-level schematic CTest entries. |
| `cpp/tests/schematic_test.cpp` | AST/IR parsing coverage. | `cpp/tests/symbol_test.cpp`; `cpp/tests/sexpr_test.cpp` | Cover MY-STM32 plus synthetic schematic nodes absent from MY-STM32. |
| `cpp/tests/schematic_export_test.cpp` | JSON/native artifact coverage. | `cpp/tests/symbol_export_test.cpp` | Assert native root/source preservation, JSON fields, and parser-internal leak exclusions. |
| `cpp/tests/schematic_command_test.cpp` | command route and diagnostics. | `cpp/tests/disa_symbol_test.cpp`; `cpp/tests/symbol_export_test.cpp` | Exercise `run_schematic_command` directly and verify exit-code-class diagnostics. |
| `scripts/cpp-ts-oracle.mjs` | migration oracle expansion. | Current inspect fixture matrix | Add schematic import/convert comparisons once C++ schematic artifacts are real. |

## Concrete Source Excerpts

### Source Ref And Unknown Retention

Use the existing source-preserving AST shape from `symbol.hpp`:

```cpp
struct UnknownKiCadEntry {
  std::string head;
  SExprNode source;
};

struct SymbolSourceRef {
  SourceSpan span;
  std::string source_text;
};
```

The schematic header should either reuse `SymbolSourceRef` or introduce an equivalent `SchematicSourceRef` with the same fields. This matters because native export must preserve original KiCad source when no IR materialization is requested.

### Stable ID Generation

`symbol_ir.cpp` encodes IDs explicitly:

```cpp
std::string property_id(std::string_view symbol_id, std::string_view key) {
  return std::string(symbol_id) + "/property:" + encode_id_segment(key);
}
```

For schematic IR, mirror the TypeScript oracle:

```ts
function stableNodeId(prefix: string, uuid: string | undefined, index: number): string {
  return uuid ? `${prefix}:${uuid}` : `${prefix}:${index}`;
}
```

### JSON Writer Pattern

`symbol_json.cpp` uses a local `JsonWriter` and explicit fields:

```cpp
void write_property(JsonWriter& json, const PropertyIR& property) {
  json.begin_object_element();
  json.string_field("id", property.id);
  json.string_field("key", property.key);
  json.string_field("value", property.value);
  write_at_field(json, "at", property.at);
  if (property.hidden) json.bool_field("hidden", *property.hidden);
  write_effects_field(json, "effects", property.effects);
  json.end_object();
}
```

`schematic_json.cpp` should copy this whitelist style. Do not serialize AST structs directly.

### Source-Preserving Export Pattern

`symbol_exporter.cpp` already preserves original KiCad source when appropriate:

```cpp
if (library.root_token == "kicad_symbol_lib" && !library.source.source_text.empty()) {
  return apply_trailing_newline_policy(library.source.source_text, trailing_newline);
}
```

Schematic native export should use the same idea for `kicad_sch`:

```cpp
if (schematic.root_token == "kicad_sch" && !schematic.source.source_text.empty()) {
  return apply_trailing_newline_policy(schematic.source.source_text, trailing_newline);
}
```

### Command Route Pattern

`symbol_command.cpp` is the closest semantic command model:

```cpp
const auto parsed = is_batch ? parse_disa_batch_input(request) : parse_symbol_input(source, format_id);
result.metrics.symbol_definition_count = parsed.ir.symbols.size();
...
const auto exported = export_symbol_artifacts(parsed.ast, parsed.ir, {
    .formats = request.formats, .filename = default_filename, .space = request.space,
    .trailing_newline = true});
```

`schematic_command.cpp` should follow this shape, but set `schematic_symbol_instance_count` and `connection_node_count` from `SchematicIR`.

### CLI Routing Pattern

`main.cpp` currently routes symbol documents to real artifacts and schematic documents to scaffold metadata. Phase 29 must replace only the schematic fallback:

```cpp
if (inspected.kind == "symbol-library") {
  const kicad_interop::SymbolCommandRequest request{...};
  return write_artifacts(kicad_interop::run_symbol_command(request, input.content), options);
}
```

Add the schematic equivalent after the symbol branch and before scaffold fallback. Keep `write_artifacts` and `safe_filename` unchanged.

## Test Patterns

### Parser/IR Unit Tests

Use fallback test shape from existing C++ tests:

```cpp
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
```

`schematic_test.cpp` should cover:

- `MY-STM32/MY-STM32.kicad_sch` root is `kicad-schematic`.
- Embedded library symbol count is non-zero.
- Symbol instance count is non-zero.
- Wire and junction counts are non-zero.
- Synthetic schematic covers bus, bus_entry, no_connect, label, global_label, hierarchical_label, sheet, sheet pin, and sheet_instances.

### JSON Leak Tests

Reuse `symbol_export_test.cpp` negative assertions:

```cpp
require(json.find("source_text") == std::string::npos, "JSON must not leak source_text.");
require(json.find("sourceText") == std::string::npos, "JSON must not leak sourceText.");
require(json.find("\"span\"") == std::string::npos, "JSON must not leak span.");
require(json.find("unknownEntries") == std::string::npos, "JSON must not leak unknownEntries.");
```

Apply the same checks to `schematic-ir-json`.

### CTest Process Tests

Follow `ExpectCliResult.cmake` for non-zero commands. Add schematic process tests for:

- `convert --input MY-STM32/MY-STM32.kicad_sch --format schematic-ir-json --filename MY-STM32`
- `convert --input MY-STM32/MY-STM32.kicad_sch --format kicad-schematic --output <build>/phase29-MY-STM32.kicad_sch`
- malformed schematic parse failure returns exit `1` with `CPP_SEXPR_PARSE_ERROR`.
- unsupported schematic target returns exit `1` with `UNSUPPORTED_SCHEMATIC_EXPORT` or equivalent blocking diagnostic.

## Execution Boundaries

Keep Phase 29 changes scoped to:

- `cpp/include/kicad_interop/schematic.hpp`
- `cpp/src/schematic_*.cpp`
- narrow additions to `cpp/src/core_contract.cpp`
- narrow additions to `cpp/cli/main.cpp`
- `cpp/CMakeLists.txt`
- `cpp/tests/schematic_*.cpp`
- `scripts/cpp-ts-oracle.mjs`

Do not add Web/API/WASM/Node provider production features. Do not delete TypeScript code before Phase 30. Do not introduce new production dependencies unless dependency pin/license/security audit is explicitly added to the plan.

## Risk Notes For Planner

- `MY-STM32` alone is insufficient for SCH-03; synthetic schematic tests are mandatory.
- `--compare-source` for schematic is not required by SCH-01..SCH-04. The plan should define explicit behavior: reject schematic `--compare-source` with a clear diagnostic, or defer schematic semantic diff to a later phase. Implementing a full schematic diff inside Phase 29 would likely enlarge scope.
- `cpp/cli/main.cpp` is already large; plan edits should be narrow and avoid moving existing CLI behavior unless required.
- `symbol_json.cpp` has a private `JsonWriter`; if schematic JSON needs one, either duplicate the small local helper or plan a focused shared JSON helper only if it keeps files under the line-count rule.
