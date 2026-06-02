---
phase: 29-schematic-export-matrix
plan: "02"
subsystem: cpp-cli
tags: [cpp20, schematic-export, json, kicad-schematic, ctest]

requires:
  - phase: 29-schematic-export-matrix
    provides: 29-01 C++ KicadSchematicAst and SchematicIR foundation
provides:
  - schematic-ir-json whitelist artifact serialization
  - source-preserving kicad-schematic artifact serialization
  - schematic export dispatcher diagnostics and native reparse guard
affects: [29-03-cli-route, 29-04-oracle-release-gate]

tech-stack:
  added: []
  patterns: [explicit JSON whitelist writer, source-text-first native export, semantic summary reparse guard]

key-files:
  created:
    - cpp/src/schematic_json.cpp
    - cpp/src/schematic_exporter.cpp
    - cpp/tests/schematic_export_test.cpp
  modified:
    - cpp/include/kicad_interop/schematic.hpp
    - cpp/CMakeLists.txt

key-decisions:
  - "schematic-ir-json serializes only SchematicIR business fields and intentionally omits CST/span/source/unknown internals."
  - "kicad-schematic export returns ast.source.source_text for original kicad_sch roots and only falls back to source_node printing when source text is absent."
  - "native schematic artifacts are reparsed and compared with a supported semantic summary before success."

patterns-established:
  - "Schematic export result mirrors symbol export result shape but uses schematic-specific diagnostic codes."
  - "JSON field names follow the TypeScript oracle camelCase contract while C++ DTOs remain snake_case."

requirements-completed: [SCH-02, SCH-03]

duration: ~10min
completed: 2026-06-02T13:09:25Z
---

# Phase 29-02: Schematic Export Matrix Summary

**C++ schematic export now emits safe `schematic-ir-json` and source-preserving `.kicad_sch` artifacts with native reparse validation.**

## Performance

- **Duration:** ~10 min
- **Started:** 2026-06-02T13:00:00Z
- **Completed:** 2026-06-02T13:09:25Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments

- Added `serialize_schematic_ir_json` with explicit whitelist output for metadata, embedded lib symbols, placed symbols, connectivity, labels, sheets and sheet instances.
- Added `serialize_kicad_schematic` and `export_schematic_artifacts` for `schematic-ir-json` and `kicad-schematic`.
- Added negative JSON leak coverage for `source_text`, `sourceText`, `"span"`, `unknownEntries`, `"raw"` and token internals.
- Added native `.kicad_sch` export tests that preserve MY-STM32 source text and reparse the generated artifact.

## Task Commits

Task-level commit splitting was not used because both tasks share the same public header additions and CMake target registration. The plan is committed as one cohesive 29-02 exporter change after verification.

## Files Created/Modified

- `cpp/src/schematic_json.cpp` - whitelist JSON serializer for `SchematicIR`.
- `cpp/src/schematic_exporter.cpp` - schematic artifact dispatcher, native serializer, unsupported-format diagnostics and reparse guard.
- `cpp/tests/schematic_export_test.cpp` - JSON leak tests, SCH-03 field coverage, native source preservation and unsupported export coverage.
- `cpp/include/kicad_interop/schematic.hpp` - schematic export DTOs and function declarations.
- `cpp/CMakeLists.txt` - schematic serializer/exporter sources and export test target registration.

## Decisions Made

- Native schematic materialization from partial IR is explicitly out of scope for Phase 29; unedited files use source-preserving CST text.
- `UNSUPPORTED_SCHEMATIC_EXPORT` is schematic-specific to avoid confusing symbol exporter diagnostics.
- `SCHEMATIC_SEMANTIC_MISMATCH` is emitted when reparse changes supported summary counts or metadata.

## Deviations from Plan

Task-level commits were collapsed into one verified plan-level commit. Scope remained limited to planned 29-02 files and behavior.

## Issues Encountered

None. Build, CTest and line-count checks passed after implementation.

## Verification

- `pnpm run build:cpp` passed.
- `ctest --test-dir cpp/build --output-on-failure -R schematic` passed: 3/3 tests.
- `pnpm run test:cpp` passed: 30/30 CTest tests.
- `pnpm run check:line-count` passed: 400-line source limit.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

29-03 can route schematic CLI commands to `export_schematic_artifacts` and reuse the existing artifact writer conventions for deterministic `.json` and `.kicad_sch` outputs.

---
*Phase: 29-schematic-export-matrix*
*Completed: 2026-06-02*
