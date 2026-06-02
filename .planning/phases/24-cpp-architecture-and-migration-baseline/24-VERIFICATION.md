# Phase 24 Verification

Verified on 2026-06-02.

## Commands

- `pnpm run test:cpp` — PASS. CMake configured `cpp/`, built `kicad_interop_cpp_core`, `kicad-interop-cpp` and `kicad_interop_cpp_contract_tests`; CTest fallback ran 1/1 tests.
- `pnpm run oracle:cpp` — PASS. C++ baseline CLI and TypeScript CLI matched `ok`、`formatId`、`kind` for `tlp250.kicad_sym`、`MY-STM32/MY-STM32.kicad_sch` and `74xGxx`.
- `pnpm run test -- tests/kicad-api.test.ts` — PASS. The current pnpm/vitest script forwarded this as a full suite run; 31 files / 229 tests passed.
- `pnpm run typecheck` — PASS.
- `pnpm run check:line-count` — PASS.

## Notes

- GoogleTest was not installed locally, so CMake used the intended offline CTest fallback.
- C++ Phase 24 emits one non-blocking `CPP_CORE_BASELINE_ONLY` warning per supported envelope; semantic parsing remains scoped to Phase 25+.
