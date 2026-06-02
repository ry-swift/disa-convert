---
phase: 29-schematic-export-matrix
plan: "01"
subsystem: cpp-cli
tags: [cpp20, kicad-schematic, sexpr, ast, ir, ctest]

requires:
  - phase: 27-s-expression-cst-and-source-preservation
    provides: source-preserving S-expression CST with span/source_text
  - phase: 28-symbol-export-matrix
    provides: SymbolLibraryAst and SymbolLibraryIR semantics reused by embedded lib_symbols
provides:
  - C++ KicadSchematicAst parser for .kicad_sch
  - C++ SchematicIR projection for SCH-03 node families
  - semantic schematic inspect metrics without CPP_PHASE26_BASELINE_ONLY
affects: [29-02-schematic-export, 29-03-cli-route, 29-04-oracle-release-gate]

tech-stack:
  added: []
  patterns: [source-preserving schematic AST, embedded symbol library parser reuse, schematic IR stable IDs]

key-files:
  created:
    - cpp/include/kicad_interop/schematic.hpp
    - cpp/src/schematic_parser.cpp
    - cpp/src/schematic_ir.cpp
    - cpp/tests/schematic_test.cpp
  modified:
    - cpp/CMakeLists.txt
    - cpp/src/core_contract.cpp

key-decisions:
  - "Schematic embedded lib_symbols reuse parse_symbol_library through a synthetic kicad_symbol_lib root."
  - "KicadSchematicAst retains the full root SExprNode as source_node for 29-02 fallback printing."
  - "inspect_source only removes CPP_PHASE26_BASELINE_ONLY after parse_kicad_schematic and to_schematic_ir both succeed."

patterns-established:
  - "Schematic typed AST nodes carry SchematicSourceRef and UnknownKiCadEntry so future KiCad nodes are not silently dropped."
  - "SchematicIR IDs follow the TypeScript oracle rule: uuid-based IDs first, index fallback second."

requirements-completed: [SCH-01, SCH-03]

duration: ~30min
completed: 2026-06-02T13:02:26Z
---

# Phase 29-01: Schematic AST and IR Foundation Summary

**C++ `.kicad_sch` typed AST and SchematicIR now parse MY-STM32 semantics, preserve unknown/source CST, and drive real inspect metrics.**

## Performance

- **Duration:** ~30 min
- **Started:** 2026-06-02T12:32:00Z
- **Completed:** 2026-06-02T13:02:26Z
- **Tasks:** 3
- **Files modified:** 7

## Accomplishments

- Added `KicadSchematicAst` and `SchematicIR` contracts with SCH-03 coverage for embedded library symbols, placed symbols, connectivity, labels, sheets, sheet pins and sheet instances.
- Implemented `parse_kicad_schematic` with source-preserving root `source_node`, per-node source refs and unknown entry retention.
- Reused the Phase 28 symbol parser for schematic `lib_symbols` by wrapping symbol children in a synthetic `kicad_symbol_lib` CST root.
- Updated `inspect_source` so schematic inputs report semantic `schematicSymbolInstanceCount` and `connectionNodeCount` without the Phase 26 baseline warning.

## Task Commits

Task-level commit splitting was not used for this plan because the contract, parser, IR and tests are mutually dependent: committing the Wave 0 scaffold alone would leave the registered CTest target without linkable implementations. The plan should be committed as one cohesive 29-01 foundation change after verification.

## Files Created/Modified

- `cpp/include/kicad_interop/schematic.hpp` - Schematic AST/IR DTOs and parser/IR function declarations.
- `cpp/src/schematic_parser.cpp` - CST to typed schematic AST parser with source and unknown retention.
- `cpp/src/schematic_ir.cpp` - AST to SchematicIR projection with stable ID rules.
- `cpp/tests/schematic_test.cpp` - MY-STM32 fixture tests, synthetic SCH-03 node coverage, wrong-root rejection and inspect metrics regression.
- `cpp/CMakeLists.txt` - schematic sources and CTest target registration.
- `cpp/src/core_contract.cpp` - semantic schematic inspect route.

## Decisions Made

- Embedded `lib_symbols` are not parsed by a divergent schematic symbol parser; the existing symbol semantics remain the source of truth.
- Root `source_node` is copied directly from the parsed `kicad_sch` root so 29-02 can print a CST fallback when `source.source_text` is unavailable.
- Schematic inspect `connectionNodeCount` includes wires, buses, bus entries, junctions, no-connects, labels, global labels, hierarchical labels and sheets.

## Deviations from Plan

Task-level commits were collapsed into one verified plan-level commit to avoid an intermediate broken build. Scope did not expand beyond 29-01 files and behavior.

## Issues Encountered

None. Build, CTest and line-count checks passed after the initial implementation.

## Verification

- `pnpm run build:cpp` passed.
- `pnpm run test:cpp` passed: 29/29 CTest tests.
- `pnpm run check:line-count` passed: 400-line source limit.
- `cpp/build/kicad-symbol-toolkit inspect --input MY-STM32/MY-STM32.kicad_sch` returned `formatId:"kicad-schematic"`, `schematicSymbolInstanceCount:15`, `connectionNodeCount:66`, and no diagnostics.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

29-02 can consume `KicadSchematicAst::source`, `KicadSchematicAst::source_node` and `SchematicIR` directly for schematic export artifacts. 29-03 can route schematic CLI commands knowing inspect already has semantic metrics.

---
*Phase: 29-schematic-export-matrix*
*Completed: 2026-06-02*
