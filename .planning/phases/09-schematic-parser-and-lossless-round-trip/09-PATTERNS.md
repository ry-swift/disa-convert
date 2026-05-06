# Phase 09 Pattern Map

**Mapped:** 2026-05-06
**Scope:** `.kicad_sch` parser, typed AST, Schematic IR and source-preserving serializer

## File Map

| Planned File | Role | Closest Existing Analog | Pattern To Reuse |
|--------------|------|-------------------------|------------------|
| `src/kicad/schematic-types.ts` | Schematic AST/IR type declarations | `src/kicad/types.ts`, `src/kicad/document-types.ts` | Export readonly interfaces, keep AST `source: SExprList`, keep `unknownEntries`, use shared primitives via type imports |
| `src/kicad/schematic-parser.ts` | CST -> schematic typed AST | `src/kicad/parser.ts`, `src/kicad/document.ts` | Parse raw input through `parseKicadDocumentRoot`; parse direct child lists explicitly; use `withOptional` for exact optional fields |
| `src/kicad/schematic-ir.ts` | Schematic AST -> Schematic IR | `src/kicad/ir.ts` | IR is renderer/editor-neutral; derive stable ids from UUIDs and lib ids; reuse `toSymbolLibraryIR` for embedded symbols |
| `src/kicad/schematic-serializer.ts` | Source-preserving schematic serializer | `src/kicad/serializer.ts` | Default preserves `root.sourceText`; explicit formatting calls `printSExprDocument` with KiCad style |
| `tests/kicad-schematic.test.ts` | Phase 9 regression tests | `tests/kicad-symbol.test.ts`, `tests/kicad-document-core.test.ts` | Read fixture with `readFileSync`; assert AST counts/exact fields; flatten S-expression tokens for formatted round-trip |
| `src/kicad/index.ts` | Public exports | `src/kicad/index.ts` existing re-export surface | Add schematic modules without removing current symbol exports |
| `src/kicad/parser.ts` | Shared symbol/property parser helpers | Current private `parseSymbol` / `parseProperty` | Expose narrow CST helper functions while preserving existing exported APIs and tests |

## Existing Code Excerpts

### Document Root Entry

`src/kicad/document.ts` already establishes the exact raw-text entry pattern:

```ts
export function parseKicadDocumentRoot(input: string): KicadDocumentRoot {
  const document = parseSExprDocument(input);
  const expression = document.expressions[0];
  if (document.expressions.length !== 1 || !isList(expression)) {
    throw new SExprParseError('KiCad document must contain one root list');
  }
  // root kind switch follows here
}
```

Phase 9 schematic parser should call this first and reject non-`schematic` roots with `SExprParseError`.

### Shared CST Helpers

`src/kicad/cst-utils.ts` already provides the core parser vocabulary:

```ts
export function directChildLists(list: SExprList, head: string): SExprList[] {
  return childLists(list).filter((child) => listHead(child) === head);
}

export function parseUuid(list: SExprList): string | undefined {
  const uuidList = listHead(list) === 'uuid' ? list : firstChildList(list, 'uuid');
  return atomValue(uuidList?.items[1]);
}
```

Use direct child scanning for schematic root sections; do not introduce recursive searching for large schematic files.

### Source-Preserving Serializer

`src/kicad/serializer.ts` already defines the safe round-trip template:

```ts
const shouldPreserveSourceText = options.preserveSourceText !== false && options.format === undefined;
if (shouldPreserveSourceText && root.sourceText !== undefined) {
  return applyTrailingNewlinePolicy(root.sourceText, options.trailingNewline ?? true);
}
```

Phase 9 schematic serializer should mirror this policy before any edit materialization exists.

## Data Flow

```text
raw .kicad_sch text
  -> parseKicadDocumentRoot(input)
  -> parseKicadSchematicCst(root)
  -> KicadSchematic AST
  -> toSchematicIR(ast)
  -> serializeKicadSchematic(ast) for unedited round-trip
```

`lib_symbols` data flow:

```text
(lib_symbols (symbol ...))
  -> parseKicadSymbolDefinitionCst(symbolList)
  -> KicadSymbolAst[]
  -> toSymbolLibraryIR({ symbols })
  -> SymbolIR[] embedded inside SchematicIR
```

## Constraints For Executors

- Keep symbol behavior regression tests green after exporting any helper from `src/kicad/parser.ts`.
- Keep all schematic parser helpers direct-child and linear in each node's child count.
- Do not write rendering code in Phase 9 plans.
- Do not introduce KiCad CLI as an automated Phase 9 dependency.
- Use Chinese comments for non-obvious parser decisions; keep technical identifiers in English.
