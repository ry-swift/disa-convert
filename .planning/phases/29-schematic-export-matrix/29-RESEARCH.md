# Phase 29: Schematic Export Matrix - Research

**Researched:** 2026-06-02  
**Domain:** C++20 KiCad `.kicad_sch` AST/IR, source-preserving export, CLI artifact contract  
**Confidence:** HIGH

## User Constraints

No `29-CONTEXT.md` exists for this phase, so there are no discuss-phase locked decisions to copy. [VERIFIED: `gsd-tools init phase-op 29`]

### Locked Scope From Prompt

- Active scope is C++20 Windows x64 native CLI only; do not plan Web/API/WASM/Node provider production work. [VERIFIED: user prompt]
- TypeScript remains a migration oracle until Phase 30 passes; use existing TypeScript schematic parser/IR/exporter behavior as oracle context. [VERIFIED: user prompt + `.planning/STATE.md`]
- Focus on `.kicad_sch` AST/IR, source-preserving export, `schematic-ir-json`, MY-STM32 regression, semantic diagnostics, and CLI contract integration. [VERIFIED: user prompt]
- Prefer current project patterns from Phase 26-28 C++ code and tests. [VERIFIED: user prompt + `cpp/` sources]
- External KiCad format details should come from official KiCad file-format docs when checked. [VERIFIED: user prompt]

### Project Constraints From AGENTS.md

- Production scope is process-level C++ CLI; Web/API/WASM/Node are historical or migration-oracle paths only. [VERIFIED: `AGENTS.md`]
- `.kicad_sym` and `.kicad_sch` must be parsed/generated as KiCad S-expressions, not regex or canvas-state text assembly. [VERIFIED: `AGENTS.md`]
- KiCad Domain IR is the semantic truth; CLI JSON, text artifacts, and diagnostics must derive from IR or source-preserving AST. [VERIFIED: `AGENTS.md`]
- Known fields enter typed AST/IR; unknown/future KiCad nodes must retain CST for write-back and must not be silently dropped. [VERIFIED: `AGENTS.md`]
- External input, text, URLs, SVG output, large files, unknown nodes, and DSYM directories require size/depth/token limits, escaping, normalized paths, and export guardrails. [VERIFIED: `AGENTS.md`]
- Hand-written source files should stay under 400 lines; current C++ files are close enough that Phase 29 should add dedicated schematic modules instead of growing `cpp/cli/main.cpp`. [VERIFIED: `AGENTS.md` + `wc -l cpp/cli/main.cpp`]
- Test source/fixtures must follow `.gitignore`; `cpp/tests/*.cpp` is explicitly unignored, while `.planning/phases/*` is ignored. [VERIFIED: `.gitignore` via `git check-ignore -v`]
- `CLAUDE.md` is absent and no project `.claude/skills/` or `.agents/skills/` `SKILL.md` files were found. [VERIFIED: `test -f CLAUDE.md`; `find . -maxdepth 4 -name SKILL.md`]

<phase_requirements>

## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| SCH-01 | C++ core can generate TypeScript-oracle-equivalent Schematic AST / SchematicIR from `.kicad_sch`. [VERIFIED: `.planning/REQUIREMENTS.md`] | Use `packages/kicad-schematic/src/schematic-types.ts`, `schematic-parser.ts`, `schematic-parser-nodes.ts`, and `schematic-ir.ts` as the field-level oracle. [VERIFIED: code grep/read] |
| SCH-02 | C++ exporter can output `kicad-schematic` and `schematic-ir-json`, with source-preserving regression on `MY-STM32/MY-STM32.kicad_sch`. [VERIFIED: `.planning/REQUIREMENTS.md`] | Mirror TS `serializeKicadSchematic` sourceText-first behavior and `serializeSchematicJson` whitelist projection. [VERIFIED: `schematic-serializer.ts`; `schematic-json.ts`] |
| SCH-03 | `.kicad_sch` export covers embedded `lib_symbols`, symbol instances, wire, bus, junction, no-connect, labels, sheets, and `sheet_instances`. [VERIFIED: `.planning/REQUIREMENTS.md`] | MY-STM32 covers embedded lib symbols, symbol instances, wires, junctions, and root sheet instance; bus/no-connect/labels/sheets need synthetic C++ fixtures because MY-STM32 has zero top-level instances for those nodes. [VERIFIED: `tests/kicad-schematic.test.ts`; `rg -c` on MY-STM32] |
| SCH-04 | Schematic export failures distinguish unsupported feature, semantic mismatch, parse failure, and IO failure. [VERIFIED: `.planning/REQUIREMENTS.md`] | Add schematic-specific diagnostics and preserve current CLI exit-code contract: semantic/parse/export failures `1`, argument `2`, IO/path/size `3`. [VERIFIED: `.planning/REQUIREMENTS.md`; `cpp/src/core_contract.cpp`; `cpp/cli/main.cpp`] |

</phase_requirements>

## Summary

Phase 29 should follow the Phase 28 symbol architecture, but with schematic-specific files: add a C++ `schematic.hpp` model header plus parser, IR builder, JSON projection, source-preserving exporter, and command-route implementation. [VERIFIED: `28-RESEARCH.md`; `28-PATTERNS.md`; `cpp/src/symbol_command.cpp`] The key difference is that `.kicad_sch` export must preserve the original root CST/source text for native `kicad-schematic` output, while `schematic-ir-json` must be a whitelist JSON projection that excludes CST/source/span/unknown internals. [VERIFIED: `schematic-serializer.ts`; `schematic-json.ts`]

Official KiCad docs define `.kicad_sch` as KiCad 6+ S-expression schematic files and document the relevant sections: header, uuid, `lib_symbols`, junction/no-connect/bus-entry/wire/bus, labels, symbols, hierarchical sheets, sheet pins, and root sheet instance. [CITED: https://dev-docs.kicad.org/en/file-formats/sexpr-schematic/] Shared S-expression syntax uses lowercase tokens, quoted UTF-8 strings, millimeter coordinates, common `at`, `pts`, `stroke`, text effects, UUIDs, and four-decimal schematic/symbol coordinate precision. [CITED: https://dev-docs.kicad.org/en/file-formats/sexpr-intro/]

**Primary recommendation:** implement Phase 29 in four planning slices: `29-01` schematic AST/IR foundation, `29-02` source-preserving `kicad-schematic` and `schematic-ir-json` exporter, `29-03` diagnostics/CLI contract route, and `29-04` MY-STM32 plus synthetic coverage and C++/TS/KiCad oracle gates. [VERIFIED: inference from Phase 28 completed plan structure + SCH-01..SCH-04 requirements]

## Architectural Responsibility Map

| Capability | Primary Tier | Secondary Tier | Rationale |
|------------|--------------|----------------|-----------|
| `.kicad_sch` root detection and bounded parse | C++ core parser | CLI input loader | Resource limits and root tokens already live in `sexpr` core; CLI only supplies bounded bytes. [VERIFIED: `cpp/include/kicad_interop/sexpr.hpp`; `cpp/cli/input_loader.cpp`] |
| Schematic typed AST | C++ schematic parser | C++ symbol parser | `lib_symbols` should reuse `parse_symbol_library`/symbol definition parsing instead of duplicating embedded symbol semantics. [VERIFIED: `schematic-parser.ts`; `cpp/src/symbol_parser.cpp`] |
| SchematicIR projection | C++ schematic IR builder | Symbol IR builder | TypeScript maps `libSymbols` through `toSymbolLibraryIR` and generates stable schematic IDs from UUID/index. [VERIFIED: `schematic-ir.ts`] |
| `schematic-ir-json` | C++ schematic JSON serializer | CLI artifact writer | JSON projection must be field-whitelisted and artifact writing stays in the CLI writer. [VERIFIED: `schematic-json.ts`; `cpp/cli/main.cpp`] |
| `kicad-schematic` export | C++ schematic exporter | Sexpr printer | Native schematic output should prefer original source/CST and reparse generated text before returning artifacts. [VERIFIED: `schematic-serializer.ts`; `sdk-export.ts`] |
| Diagnostics and exit codes | C++ schematic command route | CLI `emit`/writer | Domain failures become blocking diagnostics/exit `1`; IO and path failures stay exit `3`. [VERIFIED: `.planning/REQUIREMENTS.md`; `cpp/src/core_contract.cpp`; `cpp/cli/main.cpp`] |
| MY-STM32 regression | CTest + oracle script | KiCad CLI 10.0.1 | C++ tests should validate counts/round-trip locally, TS oracle should compare contract, and KiCad CLI should prove native readability/export. [VERIFIED: `package.json`; `scripts/cpp-ts-oracle.mjs`; `kicad-cli version`] |

## Standard Stack

### Core

| Library / Tool | Version | Purpose | Why Standard |
|----------------|---------|---------|--------------|
| C++20 | CMake `cxx_std_20` | Production implementation language for native CLI core. | Active v3.0 target is Windows x64 C++ native CLI. [VERIFIED: `cpp/CMakeLists.txt`; `AGENTS.md`] |
| In-repo S-expression CST parser/printer | Phase 27 implementation | Token/span/sourceText/unknown-node-preserving KiCad parse and print. | Required because KiCad schematic export must preserve unknown/future nodes and source text. [VERIFIED: `cpp/include/kicad_interop/sexpr.hpp`; `cpp/tests/sexpr_test.cpp`] |
| Existing C++ symbol AST/IR parser | Phase 28 implementation | Embedded schematic `lib_symbols` parser and IR source. | TypeScript oracle reuses symbol parser for `lib_symbols`; C++ should reuse Phase 28 symbol code. [VERIFIED: `schematic-parser.ts`; `cpp/include/kicad_interop/symbol.hpp`] |
| CTest / optional GoogleTest | CTest 4.3.2 local; GoogleTest optional | C++ unit/process validation. | Current CMake uses CTest fallback when GoogleTest is unavailable. [VERIFIED: `ctest --version`; `cpp/cmake/KicadInteropDependencies.cmake`] |
| TypeScript CLI/oracle | Node 22.22.2; pnpm 10.33.0 local | Migration oracle until Phase 30. | State and prompt require TS oracle retention until parity passes. [VERIFIED: `node --version`; `pnpm --version`; `.planning/STATE.md`] |
| KiCad CLI | 10.0.1 local | Golden KiCad native compatibility check. | Fixture matrix names KiCad CLI 10.0.1 as the native artifact gate. [VERIFIED: `kicad-cli version`; `.planning/REQUIREMENTS.md`] |

### Supporting

| Library / Tool | Version | Purpose | When to Use |
|----------------|---------|---------|-------------|
| CMake | 4.3.2 local | Configure/build C++ target and register CTest process gates. | Use for all Phase 29 C++ builds and tests. [VERIFIED: `cmake --version`; `cpp/CMakeLists.txt`] |
| Apple clang | 21.0.0 local dev compiler | Local macOS development compiler. | Development-only check; Windows x64 remains release target for Phase 30. [VERIFIED: `c++ --version`; `.planning/ROADMAP.md`] |
| `scripts/cpp-ts-oracle.mjs` | In-repo script | C++ vs TypeScript parity report. | Extend with schematic matrix after real C++ schematic artifacts exist. [VERIFIED: `scripts/cpp-ts-oracle.mjs`] |
| `scripts/validate-kicad-schematic-roundtrip.mjs` | In-repo script | Existing TS schematic parser/serializer/renderer/netgraph/KiCad CLI report. | Use as oracle reference, not as production route. [VERIFIED: script read] |

### Alternatives Considered

| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Source-preserving CST export | Rebuild `.kicad_sch` purely from IR | IR-only rebuild can drop unknown KiCad nodes and formatting/source details; only use for future edited materialization, not Phase 29 native export. [VERIFIED: `schematic-serializer.ts`; `AGENTS.md`] |
| Existing C++ CST parser | Regex/string scanning | Regex cannot safely handle nested S-expressions, strings, unknown nodes, spans, or resource limits. [VERIFIED: `AGENTS.md`; `sexpr.hpp`] |
| C++ production route | TypeScript CLI route | TS is oracle only until Phase 30; it must not become v3.0 production delivery. [VERIFIED: `.planning/STATE.md`; user prompt] |
| Add new JSON dependency now | Hand-written whitelist writer matching Phase 28 | Phase 28 deliberately avoids production JSON/XML dependencies until pin/license/audit; schematic JSON can reuse the small `JsonWriter` pattern unless dependency audit is explicitly widened. [VERIFIED: `cpp/cmake/KicadInteropDependencies.cmake`; `cpp/third_party/DEPENDENCIES.md`; `symbol_json.cpp`] |

**Installation:** no new production dependency is required for Phase 29 planning. [VERIFIED: dependency boundary + Phase 29 scope]

**Version verification:** C++ package versions are not npm packages; local versions were verified with `cmake --version`, `ctest --version`, `c++ --version`, `node --version`, `pnpm --version`, and `kicad-cli version`. [VERIFIED: local commands]

## Architecture Patterns

### System Architecture Diagram

```text
CLI argv/input file/stdin
  -> input_loader bounded read and directory/file classification
  -> S-expression parse with max bytes/depth/token/atom limits
  -> root detection: kicad_sch?
     -> no: existing symbol/DISA routes or unsupported diagnostics
     -> yes:
        -> schematic typed AST
           -> embedded lib_symbols via existing symbol parser
           -> schematic nodes: symbols, wires, buses, labels, sheets, sheet_instances
        -> SchematicIR projection
        -> command branch:
           -> inspect/validate/import: metrics + document JSON
           -> export/convert schematic-ir-json: whitelist JSON artifact
           -> export/convert kicad-schematic: source-preserving CST artifact
        -> export validation:
           -> reparse generated text/JSON
           -> classify unsupported feature / semantic mismatch / parse failure
        -> CLI writer
           -> stdout PC JSON envelope
           -> optional output file(s)
           -> stderr human summary
```

All stages above map to local C++/CLI boundaries already present in Phase 26-28. [VERIFIED: `cpp/cli/main.cpp`; `cpp/src/symbol_command.cpp`; `cpp/src/core_contract.cpp`]

### Recommended Project Structure

```text
cpp/
├── include/kicad_interop/
│   └── schematic.hpp          # Schematic AST/IR DTOs and public core functions
├── src/
│   ├── schematic_parser.cpp   # SExprDocument -> KicadSchematicAst
│   ├── schematic_ir.cpp       # AST -> SchematicIR
│   ├── schematic_json.cpp     # whitelist schematic-ir-json projection
│   ├── schematic_exporter.cpp # kicad-schematic + schematic-ir-json artifacts
│   └── schematic_command.cpp  # CLI route, diagnostics, metrics
└── tests/
    ├── schematic_test.cpp
    ├── schematic_export_test.cpp
    └── schematic_command_test.cpp
```

This split mirrors the completed symbol route and keeps `cpp/cli/main.cpp` below the project line-count ceiling. [VERIFIED: `28-PATTERNS.md`; `wc -l cpp/cli/main.cpp`]

### Pattern 1: Source-Preserving Native Export

**What:** Native `.kicad_sch` export should return original root `source_text` by default when no edit/materialization is requested, then reparse the content before building the artifact. [VERIFIED: `schematic-serializer.ts`; `sdk-export.ts`]

**When to use:** `convert/export --format kicad-schematic` for a parsed KiCad schematic source. [VERIFIED: `.planning/REQUIREMENTS.md`]

```cpp
// Source: TypeScript oracle `schematic-serializer.ts`, adapted to C++ shape.
std::string serialize_kicad_schematic(const SchematicAst& ast, bool trailing_newline) {
  if (!ast.source.source_text.empty()) {
    return apply_trailing_newline_policy(ast.source.source_text, trailing_newline);
  }
  return print_s_expr_document({.expressions = {ast.source_node}}, {.style = SExprPrintStyle::Kicad});
}
```

### Pattern 2: Whitelist JSON Projection

**What:** `schematic-ir-json` should serialize only supported IR fields and explicitly exclude CST/source/span/unknown entries. [VERIFIED: `schematic-json.ts`; `symbol_json.cpp`]

**When to use:** `convert/export --format schematic-ir-json` and `import` document payloads when the document kind is schematic. [VERIFIED: `sdk-export.ts`; `apps/cli/src/cli-runner.ts`]

```cpp
// Source: Phase 28 `symbol_json.cpp` pattern, applied to SchematicIR.
json.begin_object();
json.number_field("version", *ir.version);
json.begin_array_field("symbols");
for (const auto& symbol : ir.symbols) write_schematic_symbol(json, symbol);
json.end_array();
json.begin_array_field("wires");
for (const auto& wire : ir.wires) write_polyline(json, wire);
json.end_array();
json.end_object();
```

### Pattern 3: Fixture Coverage Split

**What:** MY-STM32 is the real regression fixture, but synthetic schematic fixtures are required for SCH-03 nodes absent from MY-STM32. [VERIFIED: `tests/kicad-schematic.test.ts`; `rg -c` on MY-STM32]

**When to use:** Unit tests for bus, bus_entry, no_connect, labels, hierarchical labels, sheets, and sheet pins. [VERIFIED: SCH-03 + TS synthetic test]

### Anti-Patterns to Avoid

- **Extending `core_contract.cpp` with schematic business logic:** it should remain DTO/result serialization and high-level inspect; use `schematic_command.cpp`. [VERIFIED: Phase 28 pattern]
- **Re-parsing embedded `lib_symbols` with a separate schematic-only parser:** reuse symbol AST/IR so symbol semantics stay consistent. [VERIFIED: `schematic-parser.ts`; `symbol_parser.cpp`]
- **Treating MY-STM32 as full SCH-03 coverage:** it has 15 top-level symbol instances, 57 wires, 9 junctions, 0 top-level bus/bus_entry/no_connect/labels/sheets; synthetic fixtures are mandatory. [VERIFIED: `rg -c` commands; `tests/kicad-schematic.test.ts`]
- **Returning scaffold `semanticStatus` artifacts:** Phase 29 must replace the Phase 26 metadata artifact for schematic routes. [VERIFIED: `cpp/cli/main.cpp`; `symbol_export_test.cpp`]

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| KiCad S-expression parsing | Regex/token splitting per node | Existing `parse_s_expr_document` | It already enforces UTF-8, span, source_text, depth/token/atom limits, and root detection. [VERIFIED: `sexpr.hpp`; `sexpr_test.cpp`] |
| Embedded symbol semantics | Schematic-specific symbol parser | Phase 28 `parse_symbol_library` / `to_symbol_library_ir` | TypeScript oracle maps `lib_symbols` through the symbol package; duplicating would drift. [VERIFIED: `schematic-ir.ts`] |
| Native schematic export | IR-only full file generator | Source-preserving AST/CST serializer | Unknown sections such as official image/graphical text/line nodes may be outside SCH-03 but still must survive source-preserving export. [CITED: KiCad schematic docs; VERIFIED: AGENTS.md] |
| CLI output writing | New filesystem writer | Existing `write_artifacts` | Current writer already handles file-vs-directory output, safe filename checks, and `outputFiles`. [VERIFIED: `cpp/cli/main.cpp`] |
| Semantic parity oracle | Visual/manual checks only | C++ parse/export/reparse + TS oracle + KiCad CLI | Release criteria require TS oracle comparison and KiCad CLI native readability. [VERIFIED: `.planning/ROADMAP.md`; `scripts/cpp-ts-oracle.mjs`; KiCad CLI docs] |

**Key insight:** the hard part is not writing S-expressions; it is preserving supported schematic semantics while not pretending unsupported or unknown KiCad sections were understood. [VERIFIED: AGENTS.md + official KiCad schematic sections]

## Runtime State Inventory

| Category | Items Found | Action Required |
|----------|-------------|-----------------|
| Stored data | None; no database/datastore is part of Phase 29 schematic C++ route. [VERIFIED: repo scope and `.planning/ROADMAP.md`] | None. |
| Live service config | None; active scope is local native CLI, not API/server/workflow config. [VERIFIED: AGENTS.md; `.planning/ROADMAP.md`] | None. |
| OS-registered state | None found for this phase; CLI is invoked as a local executable. [VERIFIED: `.planning/ROADMAP.md`] | None. |
| Secrets/env vars | No Phase 29 secret/env dependency identified; KiCad CLI can be found on PATH or explicit path in existing validation script. [VERIFIED: `scripts/validate-kicad-schematic-roundtrip.mjs`] | Optional `KICAD_CLI` only for validation override. |
| Build artifacts | `cpp/build/` and `cpp/build/kicad-symbol-toolkit` exist; TS dist artifacts may be needed by oracle scripts. [VERIFIED: `test -d cpp/build`; `test -x cpp/build/kicad-symbol-toolkit`; `package.json`] | Rebuild with `pnpm run build:cpp`; run package/oracle builds as needed. |

## Common Pitfalls

### Pitfall 1: Source Preservation Becomes Semantic Loss

**What goes wrong:** C++ emits a clean rebuilt `.kicad_sch` and silently drops unknown official/future sections. [VERIFIED: AGENTS.md + official KiCad docs]

**Why it happens:** AST/IR supports only SCH-03 fields, while official KiCad schematic format includes more sections such as images and graphical text/lines. [CITED: https://dev-docs.kicad.org/en/file-formats/sexpr-schematic/]

**How to avoid:** Prefer original root `source_text` for native export and retain unknown CST entries in AST. [VERIFIED: `schematic-serializer.ts`; `sexpr.hpp`]

**Warning signs:** exported file reparses but token flattening differs or unknown entries disappear. [VERIFIED: `tests/kicad-schematic.test.ts`]

### Pitfall 2: False Coverage From MY-STM32 Alone

**What goes wrong:** SCH-03 appears satisfied but bus/no-connect/label/sheet code is untested. [VERIFIED: `rg -c` on MY-STM32]

**Why it happens:** MY-STM32 has zero top-level bus, bus_entry, no_connect, label/global_label/hierarchical_label, and sheet nodes. [VERIFIED: `rg -c` on MY-STM32]

**How to avoid:** Add compact synthetic schematic fixtures matching the existing TypeScript synthetic test. [VERIFIED: `tests/kicad-schematic.test.ts`]

**Warning signs:** C++ tests only assert MY-STM32 counts: 11 embedded lib symbols, 15 symbol instances, 57 wires, 9 junctions, and root `sheet_instances`. [VERIFIED: TS tests + `rg -c`]

### Pitfall 3: JSON Projection Leaks Parser Internals

**What goes wrong:** `schematic-ir-json` exposes source text, spans, raw CST, or unknown nodes. [VERIFIED: `schematic-json.ts`; Phase 28 symbol JSON tests]

**Why it happens:** serializing AST/IR structs wholesale is faster to implement than a whitelist writer. [VERIFIED: Phase 28 research/pattern]

**How to avoid:** Use a dedicated schematic JSON writer and negative tests for `source_text`, `sourceText`, `span`, `unknownEntries`, and raw CST tokens. [VERIFIED: `symbol_export_test.cpp`; `schematic-json.ts`]

**Warning signs:** JSON artifact contains `source_text`, `sourceText`, `span`, `unknownEntries`, or `raw`. [VERIFIED: `symbol_export_test.cpp`]

### Pitfall 4: Failure Domains Collapse Into Generic Export Error

**What goes wrong:** unsupported feature, semantic mismatch, parse failure, and IO failure all return a vague diagnostic. [VERIFIED: SCH-04]

**Why it happens:** exporter validation is done after artifact writing or exceptions are caught only at the CLI boundary. [VERIFIED: `cpp/cli/main.cpp`]

**How to avoid:** classify schematic diagnostics before writing artifacts: `UNSUPPORTED_SCHEMATIC_FEATURE`, `SCHEMATIC_SEMANTIC_MISMATCH`, `CPP_SEXPR_PARSE_ERROR`, and existing `CLI_IO_ERROR`. [VERIFIED: SCH-04 + current diagnostics patterns]

**Warning signs:** failing export has `CPP_COMMAND_UNAVAILABLE` or scaffold diagnostics for `kicad-schematic` / `schematic-ir-json`. [VERIFIED: `cpp/src/core_contract.cpp`; `cpp/cli/main.cpp`]

## Code Examples

Verified patterns from current sources:

### TS Source-Preserving Schematic Export

```ts
// Source: packages/kicad-schematic/src/schematic-serializer.ts
if (shouldPreserveSourceText && root.sourceText !== undefined) {
  return applyTrailingNewlinePolicy(root.sourceText, options.trailingNewline ?? true);
}
```

### TS SchematicIR Stable ID Rule

```ts
// Source: packages/kicad-schematic/src/schematic-ir.ts
function stableNodeId(prefix: string, uuid: string | undefined, index: number): string {
  return uuid ? `${prefix}:${uuid}` : `${prefix}:${index}`;
}
```

### C++ Command Route Pattern

```cpp
// Source: cpp/src/symbol_command.cpp
const auto exported = export_symbol_artifacts(parsed.ast, parsed.ir, {
    .formats = request.formats, .filename = default_filename, .space = request.space,
    .trailing_newline = true});
```

### C++ JSON Projection Exclusion Test Pattern

```cpp
// Source: cpp/tests/symbol_export_test.cpp
require(json.find("source_text") == std::string::npos, "JSON must not leak source_text.");
require(json.find("\"span\"") == std::string::npos, "JSON must not leak span.");
```

## State Of The Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| KiCad legacy schematic `.sch` | KiCad 6+ `.kicad_sch` S-expression schematic format | Official docs cover `.kicad_sch` for KiCad 6.0+; doc last modified 2024-11-04. [CITED: KiCad schematic docs] | Phase 29 should target `.kicad_sch`, not legacy `.sch`. |
| Web/API/Node sidecar production path | Windows x64 native C++ CLI production path | v3.0 re-scope on 2026-06-02. [VERIFIED: `.planning/STATE.md`] | Planner must avoid Web/API/WASM/Node production tasks. |
| Phase 26 schematic scaffold artifact | Real C++ schematic AST/IR/export route | Phase 29 scope. [VERIFIED: `.planning/ROADMAP.md`] | Replace metadata artifact path for schematic routes. |
| Symbol-only C++ export matrix | Add schematic matrix using same file split and CLI contract | Phase 28 completed 2026-06-02. [VERIFIED: `.planning/STATE.md`; Phase 28 summaries] | Reuse architecture, not code-copy blindly. |

**Deprecated/outdated:**

- Web/Pixi/SVG/DOM as business truth is out of v3.0 production scope. [VERIFIED: AGENTS.md]
- C ABI/WASM/provider targets exist historically but are not active v3.0 production scope. [VERIFIED: `.planning/STATE.md`; `cpp/CMakeLists.txt`]
- KiCad 10.0 docs note `sch export hpgl` is non-functional in KiCad 10.0 and slated for future removal; do not use it as a validation gate. [CITED: https://docs.kicad.org/10.0/en/cli/cli.html]

## Assumptions Log

All material planning claims in this research are verified from local project files, local commands, or official KiCad documentation. No `[ASSUMED]` claims are intentionally used. [VERIFIED: source audit in this research]

| # | Claim | Section | Risk if Wrong |
|---|-------|---------|---------------|
| — | None | — | — |

## Open Questions (RESOLVED)

1. **RESOLVED — Should schematic `--compare-source` be implemented now or explicitly rejected?**  
   What we know: Phase 28 implemented `--compare-source` for symbol `kicad-symbol-lib`; SCH requirements mention semantic diagnostics but not schematic compare-source. [VERIFIED: `symbol_command.cpp`; `.planning/REQUIREMENTS.md`]  
   What's unclear: Whether PC callers expect `--compare-source` to guard schematic exports in Phase 29. [VERIFIED: absence from SCH-01..SCH-04]  
   Resolution: Phase 29 explicitly rejects schematic `--compare-source` with exit code `2`, blocking diagnostic `SCHEMATIC_COMPARE_SOURCE_UNSUPPORTED`, category `arguments`, no artifacts and no output file. Full schematic semantic diff is not part of SCH-01..SCH-04 and remains future work unless a later phase scopes it. [VERIFIED: `29-03-PLAN.md`]

2. **RESOLVED — How broad should unsupported official schematic sections be in Phase 29?**  
   What we know: SCH-03 names required supported semantics, while official docs include additional sections such as image and graphical text/line. [VERIFIED: SCH-03; CITED: KiCad schematic docs]  
   What's unclear: Whether those extra sections need typed AST now or only source-preserving retention. [VERIFIED: scope gap]  
   Resolution: Phase 29 preserves extra official/future schematic sections as unknown CST plus root source text for native `kicad-schematic` export. Typed AST/IR support is limited to SCH-03 nodes; unsupported sections only become blocking diagnostics when a future materialized or IR-only export path would need to regenerate them from typed semantics. [VERIFIED: `29-01-PLAN.md`; `29-02-PLAN.md`]

## Environment Availability

| Dependency | Required By | Available | Version | Fallback |
|------------|-------------|-----------|---------|----------|
| CMake | C++ configure/build/tests | ✓ | 4.3.2 | — |
| CTest | C++ validation | ✓ | 4.3.2 | Offline fallback tests already supported. [VERIFIED: CMake deps] |
| C++ compiler | C++20 build | ✓ | Apple clang 21.0.0 local | Windows x64 smoke remains Phase 30/release environment. [VERIFIED: local command + roadmap] |
| Node.js | TS oracle scripts | ✓ | 22.22.2 | Skip oracle only if TS dist unavailable; not acceptable for final parity. [VERIFIED: local command + STATE] |
| pnpm | TS build/oracle/test scripts | ✓ | 10.33.0 | — |
| KiCad CLI | native schematic compatibility gate | ✓ | 10.0.1 | Can run TS validation with `--no-require-kicad-cli`, but Phase 29/30 gate should require KiCad CLI. [VERIFIED: local command + scripts] |
| Graphify knowledge graph | semantic graph context | ✗ | disabled | Use source grep and planning artifacts. [VERIFIED: `graphify status`] |

**Missing dependencies with no fallback:** none for research/planning. [VERIFIED: environment probes]

**Missing dependencies with fallback:** graphify is disabled; source grep and planning docs are sufficient. [VERIFIED: `graphify status`]

## Validation Architecture

### Test Framework

| Property | Value |
|----------|-------|
| Framework | CTest with optional GoogleTest; fallback custom `main()` tests are already present. [VERIFIED: `cpp/CMakeLists.txt`] |
| Config file | `cpp/CMakeLists.txt`; dependency helper `cpp/cmake/KicadInteropDependencies.cmake`. [VERIFIED: file read] |
| Quick run command | `pnpm run test:cpp` [VERIFIED: `package.json`] |
| Full suite command | `pnpm run test:cpp && pnpm run oracle:cpp && pnpm run validate:schematic -- --require-kicad-cli` [VERIFIED: `package.json`; scripts] |

### Phase Requirements To Test Map

| Req ID | Behavior | Test Type | Automated Command | File Exists? |
|--------|----------|-----------|-------------------|--------------|
| SCH-01 | Parse MY-STM32 and synthetic schematic into C++ AST/IR with TypeScript-equivalent counts/fields. | unit | `pnpm run test:cpp` | ❌ Wave 0 `cpp/tests/schematic_test.cpp` |
| SCH-02 | Export `kicad-schematic` source-preserving artifact and `schematic-ir-json` artifact; reparse both where applicable. | unit/process | `ctest --test-dir cpp/build --output-on-failure -R schematic` | ❌ Wave 0 |
| SCH-03 | Cover embedded `lib_symbols`, symbol instances, wire, bus, junction, no-connect, labels, sheets, sheet_instances. | unit | `pnpm run test:cpp` | ❌ Wave 0 |
| SCH-04 | Distinguish unsupported feature, semantic mismatch, parse failure, and IO failure diagnostics/exit codes. | unit/process | `ctest --test-dir cpp/build --output-on-failure -R schematic` | ❌ Wave 0 |

### Sampling Rate

- **Per task commit:** `pnpm run test:cpp` or narrower CTest target after build. [VERIFIED: `package.json`]
- **Per wave merge:** `ctest --test-dir cpp/build --output-on-failure` plus relevant CLI process tests. [VERIFIED: `cpp/CMakeLists.txt`]
- **Phase gate:** `pnpm run test:cpp && pnpm run oracle:cpp && pnpm run validate:schematic -- --require-kicad-cli`. [VERIFIED: package scripts + local KiCad CLI availability]

### Wave 0 Gaps

- [ ] `cpp/include/kicad_interop/schematic.hpp` — C++ AST/IR DTOs for SCH-01/SCH-03. [VERIFIED: absent from `rg --files cpp`]
- [ ] `cpp/src/schematic_parser.cpp` — CST to typed AST. [VERIFIED: absent]
- [ ] `cpp/src/schematic_ir.cpp` — AST to `SchematicIR`. [VERIFIED: absent]
- [ ] `cpp/src/schematic_json.cpp` — `schematic-ir-json` whitelist writer. [VERIFIED: absent]
- [ ] `cpp/src/schematic_exporter.cpp` — `kicad-schematic` and `schematic-ir-json` artifacts. [VERIFIED: absent]
- [ ] `cpp/src/schematic_command.cpp` — CLI route, diagnostics, metrics. [VERIFIED: absent]
- [ ] `cpp/tests/schematic_test.cpp`, `cpp/tests/schematic_export_test.cpp`, `cpp/tests/schematic_command_test.cpp` — C++ coverage for SCH-01..SCH-04. [VERIFIED: absent; `.gitignore` allows `cpp/tests/*.cpp`]
- [ ] `scripts/cpp-ts-oracle.mjs` schematic matrix expansion — currently inspect and symbol matrix only. [VERIFIED: script read]
- [ ] `cpp/CMakeLists.txt` schematic sources/tests/CTest entries. [VERIFIED: current CMake source list]

## Security Domain

### Applicable ASVS Categories

| ASVS Category | Applies | Standard Control |
|---------------|---------|------------------|
| V2 Authentication | no | Local CLI has no auth surface in Phase 29. [VERIFIED: roadmap scope] |
| V3 Session Management | no | No session or server boundary. [VERIFIED: roadmap scope] |
| V4 Access Control | partial | Filesystem access is only via explicit CLI `--input`/`--output`; keep safe filename/output path checks. [VERIFIED: `cpp/cli/main.cpp`] |
| V5 Input Validation | yes | Use `SExprParseLimits`, UTF-8 validation, root detection, typed parser errors, and explicit unsupported diagnostics. [VERIFIED: `sexpr.hpp`; `sexpr_test.cpp`] |
| V6 Cryptography | no | No cryptographic operation in Phase 29. [VERIFIED: phase scope] |

### Known Threat Patterns For Native CLI Schematic Export

| Pattern | STRIDE | Standard Mitigation |
|---------|--------|---------------------|
| Oversized or deeply nested S-expression input | Denial of Service | Enforce max bytes/depth/token/atom limits before AST/IR. [VERIFIED: `SExprParseLimits`] |
| Unknown KiCad nodes silently dropped | Tampering | Retain CST/source text and block lossy IR-only export paths. [VERIFIED: AGENTS.md; serializer pattern] |
| Parser internals in `schematic-ir-json` | Information Disclosure | Whitelist JSON fields and negative-test `source_text`, `sourceText`, `span`, `unknownEntries`. [VERIFIED: `schematic-json.ts`; symbol JSON tests] |
| Unsafe output filename/path | Tampering | Reuse existing `safe_filename` and artifact writer; do not write before blocking diagnostics are checked. [VERIFIED: `cpp/cli/main.cpp`; Phase 28 compare-source pattern] |
| Misclassified export failure | Repudiation | Use distinct diagnostic codes/categories and preserve exit-code split. [VERIFIED: SCH-04; CLI contract] |

## Sources

### Primary (HIGH Confidence)

- `AGENTS.md` — project scope, parser/source-preservation/security/workflow constraints.
- `.planning/REQUIREMENTS.md` — SCH-01 through SCH-04 and CLI contract.
- `.planning/STATE.md` / `.planning/ROADMAP.md` — current phase, Phase 28 completion, v3.0 scope.
- `cpp/include/kicad_interop/sexpr.hpp`, `cpp/src/sexpr_parser.cpp`, `cpp/tests/sexpr_test.cpp` — CST/root/source-preservation baseline.
- `cpp/include/kicad_interop/symbol.hpp`, `cpp/src/symbol_command.cpp`, `cpp/src/symbol_exporter.cpp`, `cpp/src/symbol_json.cpp` — Phase 28 C++ architecture pattern.
- `packages/kicad-schematic/src/schematic-types.ts`, `schematic-parser.ts`, `schematic-parser-nodes.ts`, `schematic-ir.ts`, `schematic-json.ts`, `schematic-serializer.ts` — TypeScript schematic oracle.
- KiCad official schematic file format: https://dev-docs.kicad.org/en/file-formats/sexpr-schematic/
- KiCad official S-expression format: https://dev-docs.kicad.org/en/file-formats/sexpr-intro/
- KiCad 10.0 CLI docs: https://docs.kicad.org/10.0/en/cli/cli.html

### Secondary (MEDIUM Confidence)

- `tests/kicad-schematic.test.ts` — existing TS fixture/synthetic behavior coverage.
- `scripts/validate-kicad-schematic-roundtrip.mjs` — existing schematic validation report pattern.
- `scripts/cpp-ts-oracle.mjs` — current C++/TS oracle shape that needs schematic expansion.

### Tertiary (LOW Confidence)

- None used for planning recommendations.

## Metadata

**Confidence breakdown:**

- Standard stack: HIGH — verified from repo CMake/package scripts, local tool versions, and project constraints.
- Architecture: HIGH — directly mirrors completed Phase 28 C++ route and TypeScript schematic oracle.
- Pitfalls: HIGH — backed by MY-STM32 counts, TS tests, and official KiCad sections.
- External docs: HIGH — official KiCad docs were checked on 2026-06-02.

**Research date:** 2026-06-02  
**Valid until:** 2026-07-02 for project-internal architecture; 2026-06-09 for KiCad CLI/doc version-sensitive details.
