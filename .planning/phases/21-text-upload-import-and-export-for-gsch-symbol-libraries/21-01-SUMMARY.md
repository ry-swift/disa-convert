---
phase: 21-text-upload-import-and-export-for-gsch-symbol-libraries
plan: "01"
subsystem: web-import
tags: [vue, ant-design-vue, gsch-symbol-lib, symbol-import]
requires:
  - phase: 18-web-format-registry-integration
    provides: Web symbol format registry and unified import helper
  - phase: 17-symbol-dialect-registry-and-gsch-adapter
    provides: gsch_symbol_lib parser/export adapter
provides:
  - No-extension 4xxx and 74xGxx Web import helper regression
  - Symbol import accept hints including source MIME types and text/plain
  - Shared guarded file/paste import apply path with source base filename state
affects: [phase-21, web-workbench, symbol-format-registry, gsch-symbol-lib]
tech-stack:
  added: []
  patterns: [shared guarded import apply path, modal text import, source filename session state]
key-files:
  created: []
  modified:
    - src/web/App.vue
    - src/web/main.ts
    - src/web/styles.scss
    - src/web/workbench/symbol-format-registry.ts
    - tests/symbol-disa-web-integration.test.ts
key-decisions:
  - "文件上传和粘贴文本导入共用 importSymbolTextContent，blocking diagnostics 先于 editableIR 替换。"
  - "来源文件名只保存 payload.filename 到 Web 会话状态，不写入 SymbolLibraryIR。"
patterns-established:
  - "Phase 21 文本导入统一走 parseSymbolWorkbenchImportContent(content, filename)。"
  - "无扩展名文本文件选择依赖 accept hint + SDK 内容识别，而不是把 accept 当安全边界。"
requirements-completed: [TEXT-01, TEXT-02]
duration: 8min
completed: 2026-05-09
---

# Phase 21 Plan 01: Web Import Source Filename State Summary

**Web 符号工作台现在支持无扩展名 GSch 文件和粘贴文本共用同一条受保护导入链路。**

## Performance

- **Duration:** 8min
- **Started:** 2026-05-09T05:32:00Z
- **Completed:** 2026-05-09T05:40:30Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments

- `4xxx` 和 `74xGxx` 原始无扩展名内容已纳入 Web import helper 回归，均通过 SDK auto parse 识别为 `gsch-symbol-lib`。
- `SYMBOL_IMPORT_ACCEPT` 现在由 source-format 扩展名、content type 和 `text/plain` 共同生成，保留现有 KiCad/GSch/DISA suffix hint。
- `src/web/App.vue` 新增 `importSymbolTextContent`，文件上传与粘贴文本导入共用 blocking guard，并在成功导入后保存 `symbolSourceBaseName`。
- 新增 Ant Design Vue `Modal` 注册和紧凑的 GSch 文本导入弹窗样式。

## Task Commits

1. **Task 1.1 RED: no-extension regression tests** - `ead1c47` (test)
2. **Task 1.1 GREEN: import accept hints** - `768a1ef` (feat)
3. **Task 1.2: shared text import flow** - `ca0d912` (feat)

## Files Created/Modified

- `src/web/workbench/symbol-format-registry.ts` - 从 registry 生成扩展名、content type 与 `text/plain` accept hints。
- `src/web/App.vue` - 新增来源基础文件名状态、共享导入函数、粘贴导入弹窗和阻断诊断 copy。
- `src/web/main.ts` - 注册 Ant Design Vue `Modal`。
- `src/web/styles.scss` - 增加 Phase 21 GSch 文本导入弹窗布局。
- `tests/symbol-disa-web-integration.test.ts` - 覆盖 `4xxx` / `74xGxx` 无扩展名导入和 App source contract。

## Decisions Made

- 文件上传与粘贴导入复用 `importSymbolTextContent`，避免 Web 侧出现两套 blocking guard。
- `symbolSourceBaseName` 保存的是 import payload 的清理后 filename，后续导出通过 export options 使用，不污染 IR。

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered

None.

## User Setup Required

None - no external service configuration required.

## Verification

- `npm run typecheck` passed.
- `npm test -- tests/symbol-disa-web-integration.test.ts` passed.

## Next Phase Readiness

Ready for `21-02`: GSch text export preview/copy/download can now consume `symbolSourceBaseName` from successful imports.

---
*Phase: 21-text-upload-import-and-export-for-gsch-symbol-libraries*
*Completed: 2026-05-09*
