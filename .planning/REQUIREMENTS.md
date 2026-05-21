# Requirements: v2.2 Universal Symbol Dialect Toolkit

## Scope

本里程碑把现有 KiCad Web 互操作项目重规划为可复用的跨端转换工具包。重点不是新增完整 EDA 编辑器能力，而是让 Web 端和 PC 端软件都能调用同一套核心能力，稳定导入/导出 KiCad native、DISA、JSON、SVG 和 `gsch_symbol_lib` KiCad-like 符号文本格式。新增 Phase 21 负责补齐 `4xxx`、`74xGxx` 这类无扩展名文本库在 Web 端的上传、粘贴导入和文本导出体验。

## Active Requirements

### SDK Core

- [x] **SDK-01**: 调用方可以通过纯 TypeScript core package 使用 S-expression parse、symbol IR、schematic IR、serializer 和 format diagnostics，且 core 不依赖 Vue、PixiJS、DOM、浏览器下载 API 或 Node 文件系统。
- [x] **SDK-02**: 调用方可以使用稳定的 public API 完成 `parse -> IR -> export` 流程，并获得结构化 diagnostics、metrics、warnings 和 blocking errors。
- [x] **SDK-03**: 包发布结构必须显式声明 ESM、CJS、types、browser/worker/default entrypoints，避免 Web 和 PC 宿主误加载不兼容依赖。

### Symbol Dialects

- [x] **DIALECT-01**: 系统支持注册符号库方言，至少能声明 root token、generator policy、文件扩展名、MIME/content-type、关键字映射和 serializer 风格。
- [x] **DIALECT-02**: 用户可以导入 `4xxx` 和 `74xGxx` 的 `gsch_symbol_lib` 文本，得到与 KiCad Symbol IR 等价的符号、属性、图元、pin 和文本效果。
- [x] **DIALECT-03**: 用户可以把当前 `SymbolLibraryIR` 导出为 `gsch_symbol_lib` 文本，并按目标 PC 软件期望写出 root/generator 和必要关键字。
- [x] **DIALECT-04**: KiCad native `.kicad_sym` 与 `gsch_symbol_lib` 之间的受支持字段互转必须通过 semantic diff 证明不丢失 symbol/property/pin/graphic 语义。
- [x] **DIALECT-05**: 方言 adapter 必须保留未知节点和未来字段；不可表达字段必须给出 blocking diagnostic，不能静默丢弃。

### Web Integration

- [x] **WEB-01**: Web 工作台可以在符号导出目标中选择 `gsch_symbol_lib`，并复用 shared export dispatcher，不复制 KiCad/DISA 导出逻辑。
- [x] **WEB-02**: Web 导入入口可以识别 `kicad_symbol_lib` 与 `gsch_symbol_lib` 根节点，并以相同 IR 渲染/编辑/导出。
- [x] **WEB-03**: Web 下载文件名、扩展名、content type 和错误提示必须由 format registry 驱动，避免新增格式时散落修改 UI 常量。

### Text Upload Import Export

- [x] **TEXT-01**: Web 符号导入必须支持上传原始 `4xxx` 和 `74xGxx` 无扩展名文本文件，并通过内容自动识别 `gsch_symbol_lib`，不能只依赖 `.gsch_symbol_lib` 扩展名。
- [x] **TEXT-02**: Web 符号导入必须支持粘贴 `gsch_symbol_lib` 文本内容，并复用 `parseSymbolWorkbenchImportContent` 的 diagnostics、blocking guard 和 SymbolLibraryIR 输出。
- [x] **TEXT-03**: Web GSch 导出必须支持文本预览/复制和下载两种出口，且导出文件名优先继承导入来源基础名，例如 `4xxx.gsch_symbol_lib` 与 `74xGxx.gsch_symbol_lib`。
- [x] **TEXT-04**: `4xxx` 和 `74xGxx` 的文本上传、粘贴导入、GSch 文本导出、CLI stdin/stdout round-trip 和 release matrix 必须有回归测试覆盖。

### PC / CLI Integration

- [x] **CLI-01**: PC 软件可以通过 Node CLI 使用 `import`、`export`、`convert`、`inspect`、`validate` 命令，并支持 stdin/stdout 和文件路径两种调用模式。
- [x] **CLI-02**: CLI 输出必须支持机器可读 JSON diagnostics，包含 exit code、format id、source metrics、artifact metadata 和可定位错误。
- [x] **CLI-03**: Windows、macOS、Linux 调用约定必须明确，包含 UTF-8、路径空格、换行、stdout/stderr、临时文件和大文件资源限制。
- [x] **CLI-04**: 若目标 PC 软件采用 Tauri/Electron/Qt/C++ 等宿主，集成文档必须说明优先使用 npm SDK、sidecar CLI 或进程调用的边界与示例。

### Quality And Security

- [x] **QA-01**: `4xxx`、`74xGxx`、`tlp250.kicad_sym` 和 DISA fixtures 必须覆盖 parse、IR projection、serialize、round-trip 和 semantic diff。
- [x] **QA-02**: 新增方言不得破坏现有 `.kicad_sym`、`.kicad_sch`、DISA XML/JSON、SVG、PixiJS 和性能基线测试。
- [x] **QA-03**: 发布前必须验证 package entrypoints、CLI help、CLI conversion smoke tests 和 Web build。
- [ ] **QA-04**: `4xxx.kicad_sym` 必须覆盖 KiCad native -> DISA XML/JSON -> KiCad native 或 `gsch_symbol_lib` 的严格往返对比；若 DISA 路径无法字节级还原原始文件，必须输出精确差异和 blocking/警告诊断，且受支持字段的 canonical diff 与 semantic diff 必须为零。
- [x] **SEC-01**: 所有宿主入口必须复用现有输入大小、token 数、嵌套深度、URL/SVG sanitization 和 unsafe export guardrails。
- [x] **SEC-02**: CLI/sidecar 不能执行输入文件中的任何外部命令、路径引用或 URL；输出路径必须由调用方显式传入并规范化。

## Future Requirements

- Native C/C++ dynamic library 或 WASM component 形式的 in-process embedding。
- 更多 PC 软件方言和旧版 KiCad/gEDA/Lepton EDA 兼容层。
- `.kicad_pcb`、`.kicad_mod` 和 footprint/board 方言 registry。
- 后端批量转换服务、租户隔离、队列和 artifact storage。

## Out Of Scope

- 本里程碑不重写现有 TypeScript core 为 Rust/C++。
- 本里程碑不实现完整 KiCad 插件框架或 PC 软件 UI 插件，只交付可被 PC 软件调用的 SDK/CLI/sidecar 边界。
- 本里程碑不承诺支持所有 KiCad 历史格式或所有 `gsch_symbol_lib` 私有扩展；只对 fixtures 和明确映射字段负责。
- 本里程碑不新增 PCB、footprint、仿真或多人协同能力。

## Traceability

| Requirement | Phase |
|-------------|-------|
| SDK-01, SDK-02, SDK-03 | Phase 16 |
| DIALECT-01, DIALECT-02, DIALECT-03, DIALECT-04, DIALECT-05 | Phase 17 |
| WEB-01, WEB-02, WEB-03 | Phase 18 |
| TEXT-01, TEXT-02, TEXT-03, TEXT-04 | Phase 21 |
| CLI-01, CLI-02, CLI-03, CLI-04 | Phase 19 |
| QA-01, QA-02, QA-03, SEC-01, SEC-02 | Phase 20 |
| QA-04 | Phase 23 |
