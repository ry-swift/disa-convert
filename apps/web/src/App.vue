<script setup lang="ts">
import { computed, defineAsyncComponent, onMounted, ref, shallowRef, watch } from 'vue';
import {
  CopyOutlined,
  DownloadOutlined,
  DownOutlined,
  FileTextOutlined,
  ReloadOutlined,
  UploadOutlined
} from '@ant-design/icons-vue';
import type {
  EditableSymbolElementPatch,
  EditableSymbolElementRef,
  KicadPoint,
  SchematicIR,
  SymbolIR,
  SymbolLibraryIR
} from '@kicad-interop/sdk';
import { downloadPayload, sanitizeExportBaseName, type WebExportPayload } from './export/download.js';
import {
  KicadApiClientError,
  apiArtifactToWebPayload,
  createApiExportRequest,
  exportKicadArtifactViaApi,
  importKicadDocumentViaApi,
  importResultToSymbolWorkbenchPayload,
  loadKicadExampleDocumentViaApi,
  type WebKicadImportPayload
} from './api-client/kicad-api-client.js';
import type { SchematicElementSelectEvent, SchematicElementTranslateEvent } from './pixi/SchematicCanvas.js';
import type { SymbolCanvasMode, SymbolElementTranslateEvent } from './pixi/SymbolCanvas.js';
import {
  KICAD_WORKSHEET_VERSION,
  PIN_ELECTRICAL_TYPES,
  PIN_GRAPHIC_STYLES,
  SCHEMATIC_EXPORT_TARGETS,
  SCHEMATIC_FILE_NAME,
  SCHEMATIC_VIEW_MODE_OPTIONS,
  SYMBOL_EXPORT_TARGETS,
  SYMBOL_IMPORT_ACCEPT,
  SYMBOL_VIEW_MODE_OPTIONS,
  WORKBENCH_MODE_OPTIONS,
  type ExportTarget,
  type SchematicRenderMode,
  type WorkbenchMode
} from './shared-ui/options.js';
import { symbolExportTargetForSourceFormat } from './symbol-workbench/symbol-format-registry.js';
import {
  isSameWorkbenchRenderState,
  scheduleDeferredWorkbenchCommit,
  type WorkbenchRenderState
} from './shared-ui/deferred-render.js';
import { dispatchWorkbenchExport, exportButtonLabelForTarget } from './symbol-workbench/export-dispatch.js';
import {
  checkedValue,
  displayGraphicKind,
  displayPropertyKey,
  formValue,
  isTextGraphicIR,
  numericFormValue,
  updateAtAxis,
  updatePointAxis,
  type SchematicAxis
} from './shared-ui/editor-helpers.js';
import {
  activeSegmentedOptions,
  isPrimarySegmentPointer,
  segmentedEventOption
} from './shared-ui/segmented-control.js';
import {
  applySchematicEditCommand,
  translateSymbolElementIR,
  updateSymbolElementIR,
  type WebSchematicEditCommand
} from './schematic-workbench/ir-edit.js';

const loadSymbolCanvas = () => import('./pixi/SymbolCanvas.js').then((module) => module.SymbolCanvas);
const loadSchematicCanvas = () => import('./pixi/SchematicCanvas.js').then((module) => module.SchematicCanvas);
const SymbolCanvas = defineAsyncComponent(loadSymbolCanvas);
const SchematicCanvas = defineAsyncComponent(loadSchematicCanvas);
// 默认值必须跟随视图按钮配置首项；不要恢复旧硬编码 `const DEFAULT_SYMBOL_CANVAS_MODE: SymbolCanvasMode = 'kicad-svg';`
// 或 `const DEFAULT_SCHEMATIC_RENDER_MODE: SchematicRenderMode = 'svg';`，否则首次进入会错误选中 SVG。
const DEFAULT_SYMBOL_CANVAS_MODE: SymbolCanvasMode = SYMBOL_VIEW_MODE_OPTIONS[0]?.value ?? 'editor';
const DEFAULT_SCHEMATIC_RENDER_MODE: SchematicRenderMode = SCHEMATIC_VIEW_MODE_OPTIONS[0]?.value ?? 'pixi';

type ExampleDocumentStatus = 'loading' | 'ready' | 'failed';

const workbenchMode = ref<WorkbenchMode>('symbol');
const renderedWorkbenchMode = ref<WorkbenchMode>('symbol');
const canvasMode = ref<SymbolCanvasMode>(DEFAULT_SYMBOL_CANVAS_MODE);
const renderedCanvasMode = ref<SymbolCanvasMode>(DEFAULT_SYMBOL_CANVAS_MODE);
const schematicRenderMode = ref<SchematicRenderMode>(DEFAULT_SCHEMATIC_RENDER_MODE);
const renderedSchematicRenderMode = ref<SchematicRenderMode>(DEFAULT_SCHEMATIC_RENDER_MODE);
const exportTarget = ref<ExportTarget>('symbol-kicad');
const editableIR = ref<SymbolLibraryIR>(emptySymbolLibraryIR());
const symbolExampleStatus = ref<ExampleDocumentStatus>('loading');
const schematicExampleStatus = ref<ExampleDocumentStatus>('loading');
const initialLoadError = ref('');
const symbolExampleError = ref('');
const schematicExampleError = ref('');
const symbolImportInput = ref<HTMLInputElement>();
const symbolImportStatus = ref('');
const symbolSourceBaseName = ref('TLP250');
const symbolSourceText = ref('');
const isTextImportOpen = ref(false);
const textImportFilename = ref('pasted-gsch-symbols');
const textImportContent = ref('');
const isGschExportPreviewOpen = ref(false);
const gschExportPreview = shallowRef<WebExportPayload>();
const schematicSourceText = ref('');
const editableSchematicIR = ref<SchematicIR>(emptySchematicIR());
const selectedElement = ref<EditableSymbolElementRef>();
const selectedSchematicElement = ref<SchematicElementSelectEvent>();
const schematicEditDiagnostics = ref('');
const exportStatus = ref('');
const symbol = computed(() => editableIR.value.symbols[0]);
const schematicIR = computed<SchematicIR>(() => editableSchematicIR.value);
const selectedElementId = computed(() => selectedElement.value?.id ?? '');
const selectedSchematicElementId = computed(() => selectedSchematicElement.value?.id ?? '');
const svgPreviewMarkup = shallowRef('');
const schematicSvgPreviewMarkup = shallowRef('');
const hasSymbolLibrary = computed(() => editableIR.value.symbols.length > 0);
const hasSchematicDocument = computed(() => {
  const ir = schematicIR.value;
  return ir.libSymbols.length > 0
    || ir.symbols.length > 0
    || ir.wires.length > 0
    || ir.buses.length > 0
    || ir.busEntries.length > 0
    || ir.junctions.length > 0
    || ir.noConnects.length > 0
    || ir.labels.length > 0
    || ir.globalLabels.length > 0
    || ir.hierarchicalLabels.length > 0
    || ir.sheets.length > 0;
});
const canRenderSymbolCanvas = computed(() => (
  renderedWorkbenchMode.value === 'symbol'
  && renderedCanvasMode.value !== 'kicad-svg'
  && hasSymbolLibrary.value
));
const canRenderSymbolSvg = computed(() => (
  renderedWorkbenchMode.value === 'symbol'
  && renderedCanvasMode.value === 'kicad-svg'
  && hasSymbolLibrary.value
));
const canRenderSchematicCanvas = computed(() => (
  renderedWorkbenchMode.value === 'schematic'
  && renderedSchematicRenderMode.value !== 'svg'
  && hasSchematicDocument.value
));
const canRenderSchematicSvg = computed(() => (
  renderedWorkbenchMode.value === 'schematic'
  && renderedSchematicRenderMode.value === 'svg'
  && hasSchematicDocument.value
));
const renderProjectionLabel = computed(() => {
  if (renderedWorkbenchMode.value === 'schematic') {
    return renderedSchematicRenderMode.value === 'svg' ? 'SVG 投影' : 'PixiJS 画布';
  }
  return renderedCanvasMode.value === 'kicad-svg' ? 'SVG 投影' : 'PixiJS 投影';
});
const exportTargets = computed(() => workbenchMode.value === 'symbol' ? SYMBOL_EXPORT_TARGETS : SCHEMATIC_EXPORT_TARGETS);
const exportButtonLabel = computed(() => exportButtonLabelForTarget(exportTarget.value));
const canExportCurrentWorkbench = computed(() => (
  workbenchMode.value === 'symbol' ? hasSymbolLibrary.value : hasSchematicDocument.value
));
const commandStatus = computed(() => symbolImportStatus.value || exportStatus.value || initialLoadError.value);
const unitCount = computed(() => symbol.value?.units.length ?? 0);
const pinCount = computed(() => symbol.value?.units.reduce((total, unit) => total + unit.pins.length, 0) ?? 0);
const graphicCount = computed(() => symbol.value?.units.reduce((total, unit) => total + unit.graphics.length, 0) ?? 0);
const schematicSymbolCount = computed(() => schematicIR.value.symbols.length);
const schematicWireCount = computed(() => schematicIR.value.wires.length);
const schematicJunctionCount = computed(() => schematicIR.value.junctions.length);
const visibleProperties = computed(() => symbol.value?.properties.filter((property) => !property.hidden) ?? []);
const selectedProperty = computed(() => {
  const ref = selectedElement.value;
  return ref?.kind === 'property' ? symbol.value?.properties.find((property) => property.id === ref.id) : undefined;
});
const selectedGraphic = computed(() => {
  const ref = selectedElement.value;
  return ref?.kind === 'graphic' ? symbol.value?.units.flatMap((unit) => unit.graphics).find((graphic) => graphic.id === ref.id) : undefined;
});
const selectedTextGraphic = computed(() => {
  const graphic = selectedGraphic.value;
  return isTextGraphicIR(graphic) ? graphic : undefined;
});
const selectedPin = computed(() => {
  const ref = selectedElement.value;
  return ref?.kind === 'pin' ? symbol.value?.units.flatMap((unit) => unit.pins).find((pin) => pin.id === ref.id) : undefined;
});
const selectedSchematicSymbol = computed(() => {
  const ref = selectedSchematicElement.value;
  return ref?.kind === 'symbol-instance' ? schematicIR.value.symbols.find((item) => item.id === ref.id) : undefined;
});
const selectedSchematicProperties = computed(() => selectedSchematicSymbol.value?.properties ?? []);
const selectedSchematicPolyline = computed(() => {
  const ref = selectedSchematicElement.value;
  if (ref?.kind === 'wire') {
    const item = schematicIR.value.wires.find((wire) => wire.id === ref.id);
    return item ? { kind: 'wire' as const, item } : undefined;
  }
  if (ref?.kind === 'bus') {
    const item = schematicIR.value.buses.find((bus) => bus.id === ref.id);
    return item ? { kind: 'bus' as const, item } : undefined;
  }
  return undefined;
});
const selectedSchematicPolylineEndpoints = computed(() => {
  const polyline = selectedSchematicPolyline.value;
  if (!polyline || polyline.item.points.length === 0) {
    return [];
  }
  const first = polyline.item.points[0];
  const lastIndex = polyline.item.points.length - 1;
  const last = polyline.item.points[lastIndex];
  const endpoints = first ? [{ label: '起点', index: 0, point: first }] : [];
  if (last && lastIndex > 0) {
    endpoints.push({ label: '终点', index: lastIndex, point: last });
  }
  return endpoints;
});
const selectedSchematicLabel = computed(() => {
  const ref = selectedSchematicElement.value;
  if (ref?.kind === 'label') {
    const item = schematicIR.value.labels.find((label) => label.id === ref.id);
    return item ? { kind: 'label' as const, item } : undefined;
  }
  if (ref?.kind === 'global-label') {
    const item = schematicIR.value.globalLabels.find((label) => label.id === ref.id);
    return item ? { kind: 'global-label' as const, item } : undefined;
  }
  if (ref?.kind === 'hierarchical-label') {
    const item = schematicIR.value.hierarchicalLabels.find((label) => label.id === ref.id);
    return item ? { kind: 'hierarchical-label' as const, item } : undefined;
  }
  return undefined;
});
const selectedSchematicPointNode = computed(() => {
  const ref = selectedSchematicElement.value;
  if (ref?.kind === 'bus-entry') {
    const item = schematicIR.value.busEntries.find((entry) => entry.id === ref.id);
    return item ? { kind: 'bus-entry' as const, item } : undefined;
  }
  if (ref?.kind === 'junction') {
    const item = schematicIR.value.junctions.find((junction) => junction.id === ref.id);
    return item ? { kind: 'junction' as const, item } : undefined;
  }
  if (ref?.kind === 'no-connect') {
    const item = schematicIR.value.noConnects.find((noConnect) => noConnect.id === ref.id);
    return item ? { kind: 'no-connect' as const, item } : undefined;
  }
  return undefined;
});
const unsupportedSchematicSelection = computed(() => {
  if (!selectedSchematicElement.value) {
    return '';
  }
  if (selectedSchematicSymbol.value || selectedSchematicPolyline.value || selectedSchematicLabel.value || selectedSchematicPointNode.value) {
    return '';
  }
  return `${selectedSchematicElement.value.kind} 暂不支持 Web 侧编辑，导出前会被阻断或保持只读。`;
});
const activeWorkbenchMode = computed<WorkbenchMode>({
  get: () => workbenchMode.value,
  set: (mode) => setWorkbenchMode(mode)
});
const activeSymbolCanvasMode = computed<SymbolCanvasMode>({
  get: () => canvasMode.value,
  set: (mode) => setCanvasMode(mode)
});
const activeSchematicRenderMode = computed<SchematicRenderMode>({
  get: () => schematicRenderMode.value,
  set: (mode) => setSchematicRenderMode(mode)
});
const exportTargetOptions = computed(() => exportTargets.value.map((target) => ({
  value: target.key,
  label: target.label
})));
const workbenchModeOptions = computed(() => activeSegmentedOptions(WORKBENCH_MODE_OPTIONS, workbenchMode.value));
const symbolViewModeOptions = computed(() => activeSegmentedOptions(SYMBOL_VIEW_MODE_OPTIONS, canvasMode.value));
const schematicViewModeOptions = computed(() => activeSegmentedOptions(SCHEMATIC_VIEW_MODE_OPTIONS, schematicRenderMode.value));
const symbolCanvasStateKind = computed(() => symbolExampleStatus.value === 'failed' ? 'failed' : symbolExampleStatus.value === 'loading' ? 'loading' : 'empty');
const symbolCanvasStateTitle = computed(() => {
  if (symbolExampleStatus.value === 'loading') {
    return '正在加载 TLP250 样例';
  }
  if (symbolExampleStatus.value === 'failed') {
    return '符号样例加载失败';
  }
  return '当前没有可渲染符号';
});
const symbolCanvasStateMessage = computed(() => {
  if (symbolExampleStatus.value === 'loading') {
    return '正在从 Node KiCad API 读取符号样例，符号画布会在 IR 就绪后挂载。';
  }
  if (symbolExampleStatus.value === 'failed') {
    return '未拿到可渲染的符号库。可以重试样例加载，或导入本地 KiCad/GSch 符号库继续工作。';
  }
  return '符号工作台当前没有任何 symbol。请导入 `.kicad_sym`、GSch 文本或其他受支持的符号库。';
});
const schematicCanvasStateKind = computed(() => schematicExampleStatus.value === 'failed' ? 'failed' : schematicExampleStatus.value === 'loading' ? 'loading' : 'empty');
const schematicCanvasStateTitle = computed(() => {
  if (schematicExampleStatus.value === 'loading') {
    return '正在加载 MY-STM32 原理图样例';
  }
  if (schematicExampleStatus.value === 'failed') {
    return '原理图样例加载失败';
  }
  return '当前没有可渲染原理图';
});
const schematicCanvasStateMessage = computed(() => {
  if (schematicExampleStatus.value === 'loading') {
    return '正在从 Node KiCad API 读取原理图样例，画布会在 Schematic IR 就绪后挂载。';
  }
  if (schematicExampleStatus.value === 'failed') {
    return '符号工作台仍可独立使用；原理图样例可以在 API 恢复后重新加载。';
  }
  return '当前 Schematic IR 为空，原理图画布和导出入口已暂时停用。';
});

let symbolSvgRenderRequest = 0;
let schematicSvgRenderRequest = 0;
let workbenchRenderRequest = 0;
let pendingWorkbenchRenderState: WorkbenchRenderState | undefined;

onMounted(() => {
  void loadInitialWorkbenchDocuments();
});

async function loadInitialWorkbenchDocuments(): Promise<void> {
  await Promise.all([
    loadInitialSymbolExample(),
    loadInitialSchematicExample()
  ]);
}

async function loadInitialSymbolExample(): Promise<void> {
  symbolExampleStatus.value = 'loading';
  symbolExampleError.value = '';
  refreshInitialLoadError();

  try {
    const symbolExample = await loadKicadExampleDocumentViaApi('tlp250-symbol');
    if (!symbolExample.ok || symbolExample.document.kind !== 'symbol-library') {
      throw new Error(symbolExample.diagnostics[0]?.message ?? '符号样例解析失败');
    }

    editableIR.value = symbolExample.document.ir;
    symbolSourceText.value = symbolExample.sourceText;
    symbolSourceBaseName.value = symbolExample.document.ir.symbols[0]?.name ?? 'TLP250';
    selectedElement.value = undefined;
    symbolExampleStatus.value = 'ready';
  } catch (error) {
    const message = readableErrorMessage(error);
    symbolExampleStatus.value = 'failed';
    symbolExampleError.value = `TLP250 符号样例：${message}`;
    console.error('[Symbol Example Load] failed', error);
  } finally {
    refreshInitialLoadError();
  }
}

async function loadInitialSchematicExample(): Promise<void> {
  schematicExampleStatus.value = 'loading';
  schematicExampleError.value = '';
  refreshInitialLoadError();

  try {
    const schematicExample = await loadKicadExampleDocumentViaApi('my-stm32-schematic');
    if (!schematicExample.ok || schematicExample.document.kind !== 'schematic') {
      throw new Error(schematicExample.diagnostics[0]?.message ?? '原理图样例解析失败');
    }

    editableSchematicIR.value = schematicExample.document.ir;
    schematicSourceText.value = schematicExample.sourceText;
    selectedSchematicElement.value = undefined;
    schematicExampleStatus.value = 'ready';
  } catch (error) {
    const message = readableErrorMessage(error);
    schematicExampleStatus.value = 'failed';
    schematicExampleError.value = `MY-STM32 原理图样例：${message}`;
    console.error('[Schematic Example Load] failed', error);
  } finally {
    refreshInitialLoadError();
  }
}

function retryLoadSymbolExample(): void {
  void loadInitialSymbolExample();
}

function retryLoadSchematicExample(): void {
  void loadInitialSchematicExample();
}

function readableErrorMessage(error: unknown): string {
  return error instanceof Error ? error.message : '未知错误';
}

function refreshInitialLoadError(): void {
  const errors = [symbolExampleError.value, schematicExampleError.value].filter((message) => message.length > 0);
  initialLoadError.value = errors.length > 0 ? `初始样例加载未完成：${errors.join('；')}` : '';
}

function emptySymbolLibraryIR(): SymbolLibraryIR {
  return {
    symbols: []
  };
}

function emptySchematicIR(): SchematicIR {
  return {
    libSymbols: [],
    symbols: [],
    wires: [],
    buses: [],
    busEntries: [],
    junctions: [],
    noConnects: [],
    labels: [],
    globalLabels: [],
    hierarchicalLabels: [],
    sheets: [],
    sheetInstances: {
      paths: [],
      projects: []
    }
  };
}

/**
 * 读取当前业务状态对应的重型内容渲染目标。
 */
function currentWorkbenchRenderState(): WorkbenchRenderState {
  return {
    workbenchMode: workbenchMode.value,
    canvasMode: canvasMode.value,
    schematicRenderMode: schematicRenderMode.value
  };
}

/**
 * 读取当前已经提交到画布/SVG 区域的渲染状态。
 */
function renderedWorkbenchRenderState(): WorkbenchRenderState {
  return {
    workbenchMode: renderedWorkbenchMode.value,
    canvasMode: renderedCanvasMode.value,
    schematicRenderMode: renderedSchematicRenderMode.value
  };
}

/**
 * 将重型工作台内容切换推迟到按钮状态完成至少一次绘制之后，避免 Pixi 激活阻塞 segmented 选中态反馈。
 */
function deferWorkbenchRender(): void {
  const nextState = currentWorkbenchRenderState();
  if (pendingWorkbenchRenderState && isSameWorkbenchRenderState(pendingWorkbenchRenderState, nextState)) {
    return;
  }
  if (isSameWorkbenchRenderState(renderedWorkbenchRenderState(), nextState)) {
    pendingWorkbenchRenderState = undefined;
    return;
  }

  pendingWorkbenchRenderState = nextState;
  const request = ++workbenchRenderRequest;
  const commit = () => {
    if (
      request === workbenchRenderRequest
      && pendingWorkbenchRenderState
      && isSameWorkbenchRenderState(pendingWorkbenchRenderState, nextState)
    ) {
      renderedWorkbenchMode.value = nextState.workbenchMode;
      renderedCanvasMode.value = nextState.canvasMode;
      renderedSchematicRenderMode.value = nextState.schematicRenderMode;
      pendingWorkbenchRenderState = undefined;
    }
  };
  scheduleDeferredWorkbenchCommit(commit);
}

/**
 * 首帧提交后预加载非当前工作台的默认 Pixi 画布 chunk，降低首次切换工作台的动态 import 等待。
 */
function scheduleDeferredWorkbenchCanvasPreload(): void {
  if (typeof window === 'undefined') {
    return;
  }

  scheduleDeferredWorkbenchCommit(() => {
    if (DEFAULT_SYMBOL_CANVAS_MODE === 'kicad-svg') {
      void loadSymbolCanvas();
    }
    if (DEFAULT_SCHEMATIC_RENDER_MODE === 'pixi') {
      void loadSchematicCanvas();
    }
  });
}

scheduleDeferredWorkbenchCanvasPreload();

watch(
  () => [renderedWorkbenchMode.value, renderedCanvasMode.value, editableIR.value] as const,
  async () => {
    const request = ++symbolSvgRenderRequest;
    if (renderedWorkbenchMode.value !== 'symbol' || renderedCanvasMode.value !== 'kicad-svg') {
      svgPreviewMarkup.value = '';
      return;
    }

    const library = editableIR.value;
    if (library.symbols.length === 0) {
      svgPreviewMarkup.value = '';
      return;
    }
    await ensureSymbolSvgGlyphCoverage(library);
    if (request !== symbolSvgRenderRequest || library !== editableIR.value) {
      return;
    }
    const { renderSymbolLibraryToSvg } = await import('./renderers/svg-symbol-renderer.js');
    if (request === symbolSvgRenderRequest && library === editableIR.value) {
      svgPreviewMarkup.value = renderSymbolLibraryToSvg(library);
    }
  },
  { immediate: true }
);

watch(
  () => [renderedWorkbenchMode.value, renderedSchematicRenderMode.value, schematicIR.value] as const,
  async () => {
    const request = ++schematicSvgRenderRequest;
    if (renderedWorkbenchMode.value !== 'schematic' || renderedSchematicRenderMode.value !== 'svg') {
      schematicSvgPreviewMarkup.value = '';
      return;
    }

    const ir = schematicIR.value;
    if (!hasSchematicDocument.value) {
      schematicSvgPreviewMarkup.value = '';
      return;
    }
    await ensureSchematicSvgGlyphCoverage(ir);
    if (request !== schematicSvgRenderRequest || ir !== schematicIR.value) {
      return;
    }
    const { renderSchematicToSvg } = await import('./renderers/svg-schematic-renderer.js');
    if (request === schematicSvgRenderRequest && ir === schematicIR.value) {
      schematicSvgPreviewMarkup.value = renderSchematicToSvg(ir, {
        fileName: SCHEMATIC_FILE_NAME,
        kicadVersion: KICAD_WORKSHEET_VERSION
      });
    }
  },
  { immediate: true }
);

/**
 * 导出当前编辑态物化后的 KiCad 符号库文件。
 */
function exportCurrentLibrary(): void {
  void exportCurrentLibraryAsync();
}

async function exportCurrentLibraryAsync(): Promise<void> {
  const payload = await exportArtifactViaApi({
    kind: 'symbol-library',
    ir: editableIR.value,
    targetFormat: 'kicad-symbol-lib',
    fileName: symbolSourceBaseName.value,
    ...(symbolSourceText.value ? { sourceText: symbolSourceText.value } : {})
  });
  if (payload) {
    downloadPayload(payload);
    exportStatusMessage(`${payload.filename} 已生成`);
    return;
  }
}

// JSON 导出不经过 KiCad AST 物化，确保文件内容反映当前 Web 编辑态 IR。
/**
 * 导出当前 SymbolLibraryIR JSON 快照。
 */
function exportCurrentJson(): void {
  void exportCurrentJsonAsync();
}

async function exportCurrentJsonAsync(): Promise<void> {
  const payload = await exportArtifactViaApi({
    kind: 'symbol-library',
    ir: editableIR.value,
    targetFormat: 'symbol-ir-json',
    fileName: symbolSourceBaseName.value
  });
  if (payload) {
    downloadPayload(payload);
    exportStatusMessage(`${payload.filename} 已生成`);
    return;
  }
}

/**
 * 导出当前 SymbolLibraryIR 为 `gsch_symbol_lib`，由 SDK artifact contract 负责生成格式 metadata。
 */
function exportCurrentGschLibrary(): void {
  void exportCurrentGschLibraryAsync();
}

async function exportCurrentGschLibraryAsync(): Promise<void> {
  const payload = await exportArtifactViaApi({
    kind: 'symbol-library',
    ir: editableIR.value,
    targetFormat: 'gsch-symbol-lib',
    fileName: symbolSourceBaseName.value
  });
  if (payload) {
    downloadPayload(payload);
    exportStatusMessage(`${payload.filename} 已生成`);
    return;
  }
}

/**
 * 导出当前 SymbolLibraryIR 的 DISA SymbolPackage XML 与 JSON 双格式文件。
 */
function exportCurrentDisaBundle(): void {
  symbolImportStatus.value = 'Node KiCad API 暂未提供 DISA XML+JSON 导出端点，当前不会在浏览器本地序列化 DISA。';
}

/**
 * 导出当前 SymbolLibraryIR 的 SVG 投影。
 */
function exportCurrentSvg(): void {
  void exportCurrentSvgAsync();
}

async function exportCurrentSvgAsync(): Promise<void> {
  await ensureSymbolSvgGlyphCoverage(editableIR.value);
  const { renderSymbolLibraryToSvg } = await import('./renderers/svg-symbol-renderer.js');
  const payload: WebExportPayload = {
    filename: `${sanitizeExportBaseName(symbolSourceBaseName.value, ['.svg', '.kicad_sym'], 'symbol-library')}.svg`,
    content: renderSymbolLibraryToSvg(editableIR.value),
    mimeType: 'image/svg+xml;charset=utf-8',
    sizeBytes: 0
  };
  const sizedPayload = { ...payload, sizeBytes: new TextEncoder().encode(payload.content).byteLength };
  downloadPayload(sizedPayload);
  exportStatusMessage(`${sizedPayload.filename} 已生成`);
}

async function exportCurrentSchematicSvg(): Promise<void> {
  await ensureSchematicSvgGlyphCoverage(schematicIR.value);
  const { renderSchematicToSvg } = await import('./renderers/svg-schematic-renderer.js');
  const content = renderSchematicToSvg(schematicIR.value, {
    fileName: SCHEMATIC_FILE_NAME,
    kicadVersion: KICAD_WORKSHEET_VERSION
  });
  const payload: WebExportPayload = {
    filename: `${sanitizeExportBaseName(SCHEMATIC_FILE_NAME, ['.svg', '.kicad_sch'], 'schematic')}.svg`,
    content,
    mimeType: 'image/svg+xml;charset=utf-8',
    sizeBytes: new TextEncoder().encode(content).byteLength
  };
  downloadPayload(payload);
  exportStatusMessage(`${payload.filename} 已生成`);
}

async function exportArtifactViaApi(
  input: Parameters<typeof createApiExportRequest>[0]
): Promise<WebExportPayload | undefined> {
  try {
    const result = await exportKicadArtifactViaApi(createApiExportRequest(input));
    if (!result.ok) {
      throw new Error(result.diagnostics.find((diagnostic) => diagnostic.severity === 'blocking')?.message ?? 'API 导出失败');
    }
    return apiArtifactToWebPayload(result.artifact);
  } catch (error) {
    const message = error instanceof Error ? error.message : '未知错误';
    symbolImportStatus.value = `Node KiCad API 未连接，无法导出官方格式：${message}`;
    console.warn('[KiCad API Export] unavailable', error);
    return undefined;
  }
}

function exportStatusMessage(message: string): void {
  symbolImportStatus.value = message;
}

/**
 * 根据当前工作台和选择的目标分派到对应导出动作。
 */
function exportCurrentTarget(): void {
  symbolImportStatus.value = '';
  if (!canExportCurrentWorkbench.value) {
    symbolImportStatus.value = workbenchMode.value === 'symbol'
      ? '当前没有可导出的符号库，请先导入符号数据。'
      : '当前没有可导出的原理图数据，请等待样例加载完成或重试加载。';
    return;
  }
  dispatchWorkbenchExport(exportTarget.value, {
    'symbol-kicad': exportCurrentLibrary,
    'symbol-gsch': exportCurrentGschLibrary,
    'symbol-disa': exportCurrentDisaBundle,
    'symbol-json': exportCurrentJson,
    'symbol-svg': exportCurrentSvg,
    'schematic-kicad': () => {
      void exportCurrentSchematicNative();
    },
    'schematic-json': () => {
      void exportCurrentSchematicJson();
    },
    'schematic-svg': () => {
      void exportCurrentSchematicSvg();
    }
  });
}

async function exportCurrentSchematicNative(): Promise<void> {
  try {
    schematicEditDiagnostics.value = '';
    const payload = await exportArtifactViaApi({
      kind: 'schematic',
      ir: schematicIR.value,
      targetFormat: 'kicad-schematic',
      fileName: SCHEMATIC_FILE_NAME,
      sourceText: schematicSourceText.value
    });
    if (payload) {
      downloadPayload(payload);
      exportStatusMessage(`${payload.filename} 已生成`);
      return;
    }
  } catch (error) {
    handleSchematicEditError(error);
  }
}

async function exportCurrentSchematicJson(): Promise<void> {
  const payload = await exportArtifactViaApi({
    kind: 'schematic',
    ir: schematicIR.value,
    targetFormat: 'schematic-ir-json',
    fileName: SCHEMATIC_FILE_NAME
  });
  if (payload) {
    downloadPayload(payload);
    exportStatusMessage(`${payload.filename} 已生成`);
    return;
  }
}

async function refreshGschExportPreview(): Promise<WebExportPayload | undefined> {
  try {
    const apiPayload = await exportArtifactViaApi({
      kind: 'symbol-library',
      ir: editableIR.value,
      targetFormat: 'gsch-symbol-lib',
      fileName: symbolSourceBaseName.value
    });
    if (apiPayload) {
      gschExportPreview.value = apiPayload;
      return apiPayload;
    }
  } catch (error) {
    const message = error instanceof Error ? error.message : '未知错误';
    symbolImportStatus.value = `导出失败：${message}`;
    console.error('[GSch Symbol Export Preview] failed', error);
    return undefined;
  }
}

async function openGschExportPreview(): Promise<void> {
  symbolImportStatus.value = '';
  if (!hasSymbolLibrary.value) {
    symbolImportStatus.value = '当前没有可预览的符号库，请先导入符号数据。';
    return;
  }
  const payload = await refreshGschExportPreview();
  if (payload) {
    isGschExportPreviewOpen.value = true;
  }
}

async function copyGschExportText(): Promise<void> {
  const payload = gschExportPreview.value ?? await refreshGschExportPreview();
  if (!payload) {
    return;
  }

  try {
    if (typeof navigator.clipboard?.writeText !== 'function') {
      throw new Error('Clipboard API unavailable');
    }
    await navigator.clipboard.writeText(payload.content);
    symbolImportStatus.value = 'GSch 文本已复制';
  } catch {
    symbolImportStatus.value = '复制失败：浏览器拒绝访问剪贴板，请在文本框中手动复制。';
  }
}

async function downloadGschExportPreview(): Promise<void> {
  const apiPayload = await exportArtifactViaApi({
    kind: 'symbol-library',
    ir: editableIR.value,
    targetFormat: 'gsch-symbol-lib',
    fileName: symbolSourceBaseName.value
  });
  if (apiPayload) {
    downloadPayload(apiPayload);
    gschExportPreview.value = apiPayload;
    exportStatusMessage(`${apiPayload.filename} 已生成`);
    return;
  }
}

/**
 * 打开符号库文件选择器。
 */
function openSymbolImportDialog(): void {
  symbolImportInput.value?.click();
}

/**
 * 在 pointerdown 捕获阶段提前切换工作台，让本地 active class 早于 AntD motion 生效。
 */
function handleWorkbenchSegmentPointerDown(event: PointerEvent): void {
  if (!isPrimarySegmentPointer(event)) {
    return;
  }
  const option = segmentedEventOption(event, WORKBENCH_MODE_OPTIONS);
  if (option) {
    setWorkbenchMode(option.value);
  }
}

/**
 * 处理工作台 segmented 点击。兼容键盘/辅助技术触发的 click，并保持再次点击恢复默认视图语义。
 */
function handleWorkbenchSegmentClick(event: MouseEvent): void {
  const option = segmentedEventOption(event, WORKBENCH_MODE_OPTIONS);
  if (option) {
    setWorkbenchMode(option.value);
  }
}

/**
 * 在 pointerdown 捕获阶段提前切换符号工作台视图。
 */
function handleSymbolViewSegmentPointerDown(event: PointerEvent): void {
  if (!isPrimarySegmentPointer(event)) {
    return;
  }
  const option = segmentedEventOption(event, SYMBOL_VIEW_MODE_OPTIONS);
  if (option) {
    setCanvasMode(option.value);
  }
}

/**
 * 处理符号工作台视图按钮点击，保证点击事件与延迟渲染状态始终同步。
 */
function handleSymbolViewSegmentClick(event: MouseEvent): void {
  const option = segmentedEventOption(event, SYMBOL_VIEW_MODE_OPTIONS);
  if (option) {
    setCanvasMode(option.value);
  }
}

/**
 * 在 pointerdown 捕获阶段提前切换原理图工作台视图。
 */
function handleSchematicViewSegmentPointerDown(event: PointerEvent): void {
  if (!isPrimarySegmentPointer(event)) {
    return;
  }
  const option = segmentedEventOption(event, SCHEMATIC_VIEW_MODE_OPTIONS);
  if (option) {
    setSchematicRenderMode(option.value);
  }
}

/**
 * 处理原理图工作台视图按钮点击，避免点击已选项时用户感知为“没反应”。
 */
function handleSchematicViewSegmentClick(event: MouseEvent): void {
  const option = segmentedEventOption(event, SCHEMATIC_VIEW_MODE_OPTIONS);
  if (option) {
    setSchematicRenderMode(option.value);
  }
}

/**
 * 导入受支持符号库文件，仅在无阻断诊断时替换当前符号库状态。
 */
async function importSymbolFile(event: Event): Promise<void> {
  const input = event.target as HTMLInputElement;
  const file = input.files?.[0];
  input.value = '';
  if (!file) {
    return;
  }

  try {
    await importSymbolTextContent(await file.text(), file.name);
  } catch (error) {
    const message = error instanceof Error ? error.message : '未知错误';
    symbolImportStatus.value = `导入失败：${message}`;
    console.error('[Symbol Workbench Import] failed', error);
  }
}

/**
 * 统一处理文件上传和粘贴文本导入，确保阻断诊断不会替换当前 SymbolLibraryIR。
 */
async function importSymbolTextContent(content: string, filename: string): Promise<boolean> {
  const payload = await importSymbolViaApi(content, filename);
  const blocking = payload.diagnostics.find((diagnostic) => diagnostic.severity === 'blocking');
  if (blocking) {
    symbolImportStatus.value = `导入失败：${blocking.message}。当前符号库未被替换，请修正文本后重试。`;
    return false;
  }

  symbolSourceBaseName.value = payload.filename;
  symbolSourceText.value = content;
  editableIR.value = payload.library;
  symbolExampleStatus.value = 'ready';
  symbolExampleError.value = '';
  refreshInitialLoadError();
  setWorkbenchMode('symbol');
  selectedElement.value = undefined;
  exportTarget.value = symbolExportTargetForSourceFormat(payload.sourceFormat);
  symbolImportStatus.value = `已导入 ${symbolImportSourceLabel(payload.sourceFormat)}：${payload.symbolCount} 个 symbol，${payload.diagnostics.length} 条诊断`;
  return true;
}

async function importSymbolViaApi(
  content: string,
  filename: string
): Promise<WebKicadImportPayload> {
  try {
    const result = await importKicadDocumentViaApi(content, filename);
    if (!result.ok) {
      throw new KicadApiClientError(
        400,
        result.diagnostics.find((diagnostic) => diagnostic.severity === 'blocking')?.message ?? 'API 导入失败',
        result
      );
    }
    return importResultToSymbolWorkbenchPayload(result, content, filename);
  } catch (error) {
    if (error instanceof KicadApiClientError && error.status < 500) {
      const diagnostics = error.result?.diagnostics ?? [{
        severity: 'blocking' as const,
        code: 'KICAD_API_IMPORT_FAILED',
        category: 'parser' as const,
        message: error.message
      }];
      return {
        filename,
        byteSize: new TextEncoder().encode(content).byteLength,
        sourceFormat: 'kicad-symbol-lib',
        library: emptySymbolLibraryIR(),
        symbolCount: 0,
        diagnostics,
        parseProviderId: 'current-typescript',
        sourceHash: ''
      };
    }
    throw new KicadApiClientError(
      503,
      `Node KiCad API 未连接，无法导入官方格式：${error instanceof Error ? error.message : '未知错误'}`
    );
  }
}

function openTextImportDialog(): void {
  textImportFilename.value = 'pasted-gsch-symbols';
  textImportContent.value = '';
  symbolImportStatus.value = '';
  isTextImportOpen.value = true;
}

function closeTextImportDialog(): void {
  isTextImportOpen.value = false;
}

async function submitTextImport(): Promise<void> {
  if (textImportContent.value.trim().length === 0) {
    symbolImportStatus.value = '请输入 GSch 符号库文本后再导入。';
    return;
  }

  try {
    const imported = await importSymbolTextContent(
      textImportContent.value,
      textImportFilename.value || 'pasted-gsch-symbols'
    );
    if (imported) {
      closeTextImportDialog();
    }
  } catch (error) {
    const message = error instanceof Error ? error.message : '未知错误';
    symbolImportStatus.value = `导入失败：${message}`;
    console.error('[Symbol Workbench Text Import] failed', error);
  }
}

function symbolImportSourceLabel(sourceFormat: string): string {
  switch (sourceFormat) {
    case 'gsch-symbol-lib':
      return 'GSch 符号库';
    case 'kicad-symbol-lib':
      return 'KiCad 符号库';
    case 'disa-xml-dsym':
    case 'disa-json-dsym':
      return 'DISA 符号库';
    default:
      return '符号库';
  }
}

/**
 * 切换符号画布模式，并清除当前符号选择态。
 */
function setCanvasMode(mode: SymbolCanvasMode): void {
  const isAlreadyCurrent = canvasMode.value === mode && selectedElement.value === undefined;
  if (isAlreadyCurrent) {
    deferWorkbenchRender();
    return;
  }

  canvasMode.value = mode;
  selectedElement.value = undefined;
  deferWorkbenchRender();
}

/**
 * 切换符号/原理图工作台，并恢复该工作台视图分段控件的首个默认状态。
 */
function setWorkbenchMode(mode: WorkbenchMode): void {
  const nextCanvasMode = mode === 'symbol' ? DEFAULT_SYMBOL_CANVAS_MODE : canvasMode.value;
  const nextSchematicRenderMode = mode === 'schematic' ? DEFAULT_SCHEMATIC_RENDER_MODE : schematicRenderMode.value;
  const nextExportTarget: ExportTarget = mode === 'symbol' ? 'symbol-kicad' : 'schematic-kicad';
  const isAlreadyCurrent = workbenchMode.value === mode
    && canvasMode.value === nextCanvasMode
    && schematicRenderMode.value === nextSchematicRenderMode
    && exportTarget.value === nextExportTarget
    && selectedElement.value === undefined
    && selectedSchematicElement.value === undefined;
  if (isAlreadyCurrent) {
    deferWorkbenchRender();
    return;
  }

  workbenchMode.value = mode;
  // 工作台按钮承担“回到该工作台默认视图”的语义：
  // 否则在“符号 + SVG 预览”或“原理图 + SVG 投影”下再次点击当前工作台按钮时，
  // 只会重复写入相同 workbenchMode，用户会看到页面没有任何变化。
  if (mode === 'symbol') {
    canvasMode.value = nextCanvasMode;
  } else {
    schematicRenderMode.value = nextSchematicRenderMode;
  }
  exportTarget.value = nextExportTarget;
  selectedElement.value = undefined;
  selectedSchematicElement.value = undefined;
  deferWorkbenchRender();
}

/**
 * 确保当前符号 SVG 投影所需的 NewStroke 字形已可用；ASCII 首屏只使用基础字形。
 */
async function ensureSymbolSvgGlyphCoverage(library: SymbolLibraryIR): Promise<void> {
  await ensureStrokeGlyphCoverageForTexts(library.symbols.flatMap(collectSymbolStrokeTexts));
}

/**
 * 确保当前原理图 SVG 投影所需的 NewStroke 字形已可用；超出基础 ASCII 时才下载完整字形表。
 */
async function ensureSchematicSvgGlyphCoverage(ir: SchematicIR): Promise<void> {
  await ensureStrokeGlyphCoverageForTexts([
    ...ir.libSymbols.flatMap(collectSymbolStrokeTexts),
    ...ir.symbols.flatMap((symbolInstance) => symbolInstance.properties.map((property) => property.value)),
    ...ir.labels.flatMap(collectSchematicLabelStrokeTexts),
    ...ir.globalLabels.flatMap(collectSchematicLabelStrokeTexts),
    ...ir.hierarchicalLabels.flatMap(collectSchematicLabelStrokeTexts),
    ...ir.sheets.flatMap((sheet) => [
      ...sheet.properties.map((property) => property.value),
      ...sheet.pins.map((pin) => pin.name)
    ])
  ]);
}

async function ensureStrokeGlyphCoverageForTexts(texts: readonly string[]): Promise<void> {
  const uniqueTexts = [...new Set(texts.filter((text) => text.length > 0))];
  if (uniqueTexts.length === 0) {
    return;
  }

  const { ensureStrokeGlyphCoverage } = await import('./renderers/newstroke-text.js');
  await Promise.all(uniqueTexts.map((text) => ensureStrokeGlyphCoverage(text)));
}

function collectSymbolStrokeTexts(symbol: SymbolIR): readonly string[] {
  return [
    ...symbol.properties.map((property) => property.value),
    ...symbol.units.flatMap((unit) => [
      ...unit.graphics.flatMap((graphic) => graphic.ast.kind === 'text' ? [graphic.ast.value] : []),
      ...unit.pins.flatMap((pin) => [pin.name ?? '', pin.number ?? ''])
    ])
  ];
}

function collectSchematicLabelStrokeTexts(
  label: SchematicIR['labels'][number]
): readonly string[] {
  return [
    label.text,
    ...label.properties.map((property) => property.value)
  ];
}

/**
 * 切换原理图渲染模式，并清除原理图选择态。
 */
function setSchematicRenderMode(mode: SchematicRenderMode): void {
  const isAlreadyCurrent = schematicRenderMode.value === mode && selectedSchematicElement.value === undefined;
  if (isAlreadyCurrent) {
    deferWorkbenchRender();
    return;
  }

  schematicRenderMode.value = mode;
  selectedSchematicElement.value = undefined;
  deferWorkbenchRender();
}

/**
 * 记录当前选中的符号元素引用。
 */
function selectElement(ref: EditableSymbolElementRef): void {
  selectedElement.value = ref;
}

/**
 * 记录当前选中的原理图元素。
 */
function selectSchematicElement(event: SchematicElementSelectEvent): void {
  selectedSchematicElement.value = event;
}

/**
 * 将 PixiJS 原理图拖拽事件应用为 SchematicIR 命令。
 */
function translateSchematicElement(event: SchematicElementTranslateEvent): void {
  void applySchematicCommand({
    type: 'translate',
    ref: event.ref,
    deltaMm: event.deltaMm
  });
  selectedSchematicElement.value = {
    id: event.ref.id,
    kind: event.ref.kind
  };
}

/**
 * 将 PixiJS 拖拽事件转换为 IR 平移命令。
 */
function translateElement(event: SymbolElementTranslateEvent): void {
  void translateElementAsync(event);
  selectedElement.value = event.ref;
}

async function translateElementAsync(event: SymbolElementTranslateEvent): Promise<void> {
  editableIR.value = translateSymbolElementIR(editableIR.value, event.ref, event.deltaMm);
}

/**
 * 对当前选中元素应用 Inspector 表单补丁。
 */
function updateSelectedElement(patch: EditableSymbolElementPatch): void {
  if (!selectedElement.value) {
    return;
  }
  void updateSelectedElementAsync(selectedElement.value, patch);
}

async function updateSelectedElementAsync(
  ref: EditableSymbolElementRef,
  patch: EditableSymbolElementPatch
): Promise<void> {
  editableIR.value = updateSymbolElementIR(editableIR.value, ref, patch);
}

/**
 * 从输入事件读取字符串值并更新选中元素 value。
 */
function updateSelectedValue(event: Event): void {
  updateSelectedElement({ value: formValue(event) });
}

/**
 * 更新选中 pin 的名称。
 */
function updatePinName(event: Event): void {
  updateSelectedElement({ pinName: formValue(event) });
}

/**
 * 更新选中 pin 的编号。
 */
function updatePinNumber(event: Event): void {
  updateSelectedElement({ pinNumber: formValue(event) });
}

/**
 * 更新选中 pin 的电气类型。
 */
function updatePinElectricalType(event: Event): void {
  updateSelectedElement({ electricalType: formValue(event) });
}

/**
 * 更新选中 pin 的图形样式。
 */
function updatePinGraphicStyle(event: Event): void {
  updateSelectedElement({ graphicStyle: formValue(event) });
}

/**
 * 更新选中 pin 的长度，忽略非有限数值。
 */
function updatePinLength(event: Event): void {
  const value = Number(formValue(event));
  if (Number.isFinite(value)) {
    updateSelectedElement({ pinLength: value });
  }
}

/**
 * 更新选中 pin 的隐藏状态。
 */
function updatePinHidden(event: Event): void {
  updateSelectedElement({ hidden: checkedValue(event) });
}

/**
 * 更新选中图元的 stroke 宽度，忽略非有限数值。
 */
function updateGraphicStrokeWidth(event: Event): void {
  const value = Number(formValue(event));
  if (Number.isFinite(value)) {
    updateSelectedElement({ strokeWidth: value });
  }
}

/**
 * 对当前原理图编辑态应用命令，并把阻断诊断收敛为 inspector 文本。
 */
async function applySchematicCommand(command: WebSchematicEditCommand): Promise<void> {
  try {
    editableSchematicIR.value = applySchematicEditCommand(editableSchematicIR.value, command);
    schematicEditDiagnostics.value = '';
  } catch (error) {
    handleSchematicEditError(error);
  }
}

/**
 * 更新选中 schematic symbol instance 的坐标。
 */
function updateSchematicSymbolCoordinate(axis: SchematicAxis, event: Event): void {
  const value = numericFormValue(event);
  const target = selectedSchematicSymbol.value;
  if (value === undefined || !target?.at) {
    return;
  }
  void applySchematicCommand({
    type: 'update',
    ref: { kind: 'symbol-instance', id: target.id },
    patch: { at: updateAtAxis(target.at, axis, value) }
  });
}

/**
 * 更新 schematic symbol instance property 值，包含隐藏属性。
 */
function updateSchematicPropertyValue(propertyId: string, event: Event): void {
  void applySchematicCommand({
    type: 'update',
    ref: { kind: 'property', id: propertyId },
    patch: { value: formValue(event) }
  });
}

/**
 * 更新选中 wire/bus 的指定端点坐标。
 */
function updateSchematicPolylinePoint(
  kind: 'wire' | 'bus',
  id: string,
  pointIndex: number,
  point: KicadPoint,
  axis: SchematicAxis,
  event: Event
): void {
  const value = numericFormValue(event);
  if (value === undefined) {
    return;
  }
  void applySchematicCommand({
    type: 'update',
    ref: { kind, id },
    patch: {
      pointIndex,
      point: updatePointAxis(point, axis, value)
    }
  });
}

/**
 * 更新 label/global_label/hierarchical_label 文本。
 */
function updateSelectedSchematicLabelValue(event: Event): void {
  const target = selectedSchematicLabel.value;
  if (!target) {
    return;
  }
  void applySchematicCommand({
    type: 'update',
    ref: { kind: target.kind, id: target.item.id },
    patch: { value: formValue(event) }
  });
}

/**
 * 更新 label/global_label/hierarchical_label 的 at 坐标。
 */
function updateSelectedSchematicLabelCoordinate(axis: SchematicAxis, event: Event): void {
  const value = numericFormValue(event);
  const target = selectedSchematicLabel.value;
  if (value === undefined || !target?.item.at) {
    return;
  }
  void applySchematicCommand({
    type: 'update',
    ref: { kind: target.kind, id: target.item.id },
    patch: { at: updateAtAxis(target.item.at, axis, value) }
  });
}

/**
 * 更新 junction/no_connect/bus_entry 的 at 坐标。
 */
function updateSelectedSchematicPointNodeCoordinate(axis: SchematicAxis, event: Event): void {
  const value = numericFormValue(event);
  const target = selectedSchematicPointNode.value;
  if (value === undefined || !target?.item.at) {
    return;
  }
  void applySchematicCommand({
    type: 'update',
    ref: { kind: target.kind, id: target.item.id },
    patch: { at: updateAtAxis(target.item.at, axis, value) }
  });
}

/**
 * 把命令层诊断转换为用户可读文本；未知异常继续抛出以暴露真正程序错误。
 */
function handleSchematicEditError(error: unknown): void {
  if (isSchematicEditError(error)) {
    schematicEditDiagnostics.value = error.diagnostics
      .map((diagnostic) => `${diagnostic.code}: ${diagnostic.message}`)
      .join('；');
    console.error('[KiCad Schematic Edit] blocked', error);
    return;
  }
  throw error;
}

function isSchematicEditError(error: unknown): error is {
  readonly name: 'SchematicEditError';
  readonly diagnostics: readonly { readonly code: string; readonly message: string }[];
} {
  return typeof error === 'object'
    && error !== null
    && (error as { name?: unknown }).name === 'SchematicEditError'
    && Array.isArray((error as { diagnostics?: unknown }).diagnostics);
}

</script>

<template>
  <main class="app-shell">
    <section class="workspace">
      <header class="topbar">
        <div class="brand-block">
          <span class="eyebrow">KiCad Symbol Web Renderer</span>
          <h1>{{ workbenchMode === 'symbol' ? (symbol?.name ?? '未知符号') : SCHEMATIC_FILE_NAME }}</h1>
        </div>

        <div class="topbar-controls">
          <div class="command-bar" role="toolbar" aria-label="工作台操作">
            <div class="mode-cluster" aria-label="工作台与视图模式">
              <a-tooltip title="切换符号库与原理图工作台">
                <a-segmented
                  v-model:value="activeWorkbenchMode"
                  class="toolbar-segmented workbench-segmented"
                  :options="workbenchModeOptions"
                  size="small"
                  @pointerdown.capture="handleWorkbenchSegmentPointerDown"
                  @click.capture="handleWorkbenchSegmentClick"
                />
              </a-tooltip>

              <div class="view-mode-control" aria-label="当前工作台视图">
                <span class="view-mode-prefix">视图</span>
                <a-tooltip title="切换当前工作台的画布和 SVG 投影">
                  <a-segmented
                    v-if="workbenchMode === 'symbol'"
                    v-model:value="activeSymbolCanvasMode"
                    class="toolbar-segmented view-segmented"
                    :options="symbolViewModeOptions"
                    size="small"
                    @pointerdown.capture="handleSymbolViewSegmentPointerDown"
                    @click.capture="handleSymbolViewSegmentClick"
                  />
                  <a-segmented
                    v-else
                    v-model:value="activeSchematicRenderMode"
                    class="toolbar-segmented view-segmented"
                    :options="schematicViewModeOptions"
                    size="small"
                    @pointerdown.capture="handleSchematicViewSegmentPointerDown"
                    @click.capture="handleSchematicViewSegmentClick"
                  />
                </a-tooltip>
              </div>
            </div>

            <span class="toolbar-divider" aria-hidden="true" />

            <a-button
              v-if="workbenchMode === 'symbol'"
              class="import-button"
              size="small"
              @click="openSymbolImportDialog"
            >
              <template #icon>
                <UploadOutlined />
              </template>
              导入
            </a-button>
            <input
              ref="symbolImportInput"
              type="file"
              :accept="SYMBOL_IMPORT_ACCEPT"
              style="display: none"
              @change="importSymbolFile"
            >
            <a-button
              v-if="workbenchMode === 'symbol'"
              class="import-button"
              size="small"
              @click="openTextImportDialog"
            >
              <template #icon>
                <FileTextOutlined />
              </template>
              导入文本
            </a-button>

            <div class="export-control" aria-label="导出当前工作台">
              <span class="export-format-label">格式</span>
              <a-select
                v-model:value="exportTarget"
                class="export-select"
                :options="exportTargetOptions"
                size="small"
                aria-label="导出格式"
              >
                <template #suffixIcon>
                  <DownOutlined />
                </template>
              </a-select>
              <a-button
                type="primary"
                class="export-button"
                size="small"
                :disabled="!canExportCurrentWorkbench"
                @click="exportCurrentTarget"
              >
                <template #icon>
                  <DownloadOutlined />
                </template>
                {{ exportButtonLabel }}
              </a-button>
            </div>
            <a-button
              v-if="workbenchMode === 'symbol' && exportTarget === 'symbol-gsch'"
              class="import-button"
              size="small"
              :disabled="!hasSymbolLibrary"
              @click="openGschExportPreview"
            >
              <template #icon>
                <FileTextOutlined />
              </template>
              预览 GSch 文本
            </a-button>

            <span v-if="commandStatus" class="export-status" aria-live="polite">
              <FileTextOutlined />
              {{ commandStatus }}
            </span>
          </div>
        </div>
      </header>

      <div
        v-if="renderedWorkbenchMode === 'symbol' && !hasSymbolLibrary"
        :class="['canvas-state-panel', `canvas-state-panel--${symbolCanvasStateKind}`]"
        :aria-busy="symbolExampleStatus === 'loading'"
      >
        <div class="canvas-state-panel__content">
          <span class="canvas-state-panel__eyebrow">Symbol IR</span>
          <h2>{{ symbolCanvasStateTitle }}</h2>
          <p>{{ symbolCanvasStateMessage }}</p>
          <div
            v-if="symbolExampleStatus === 'loading'"
            class="canvas-state-panel__loading"
            role="status"
            aria-live="polite"
          >
            <span class="canvas-state-panel__spinner" aria-hidden="true" />
            <span>样例加载中</span>
          </div>
          <p v-if="symbolExampleStatus === 'failed' && symbolExampleError" class="canvas-state-panel__error">
            {{ symbolExampleError }}
          </p>
          <div v-if="symbolExampleStatus !== 'loading'" class="canvas-state-panel__actions">
            <a-button v-if="symbolExampleStatus === 'failed'" @click="retryLoadSymbolExample">
              <template #icon>
                <ReloadOutlined />
              </template>
              重试加载样例
            </a-button>
            <a-button @click="openSymbolImportDialog">
              <template #icon>
                <UploadOutlined />
              </template>
              导入
            </a-button>
            <a-button @click="openTextImportDialog">
              <template #icon>
                <FileTextOutlined />
              </template>
              导入文本
            </a-button>
          </div>
        </div>
      </div>

      <div
        v-if="canRenderSymbolSvg"
        class="svg-preview"
        aria-label="SVG KiCad symbol preview"
        v-html="svgPreviewMarkup"
      />

      <div
        v-if="renderedWorkbenchMode === 'schematic' && !hasSchematicDocument"
        :class="['canvas-state-panel', `canvas-state-panel--${schematicCanvasStateKind}`]"
        :aria-busy="schematicExampleStatus === 'loading'"
      >
        <div class="canvas-state-panel__content">
          <span class="canvas-state-panel__eyebrow">Schematic IR</span>
          <h2>{{ schematicCanvasStateTitle }}</h2>
          <p>{{ schematicCanvasStateMessage }}</p>
          <div
            v-if="schematicExampleStatus === 'loading'"
            class="canvas-state-panel__loading"
            role="status"
            aria-live="polite"
          >
            <span class="canvas-state-panel__spinner" aria-hidden="true" />
            <span>样例加载中</span>
          </div>
          <p v-if="schematicExampleStatus === 'failed' && schematicExampleError" class="canvas-state-panel__error">
            {{ schematicExampleError }}
          </p>
          <div v-if="schematicExampleStatus === 'failed'" class="canvas-state-panel__actions">
            <a-button @click="retryLoadSchematicExample">
              <template #icon>
                <ReloadOutlined />
              </template>
              重试加载样例
            </a-button>
          </div>
        </div>
      </div>

      <div
        v-if="canRenderSchematicSvg"
        class="schematic-svg-preview"
        aria-label="SVG KiCad schematic preview"
        v-html="schematicSvgPreviewMarkup"
      />

      <KeepAlive>
        <SymbolCanvas
          v-if="canRenderSymbolCanvas"
          key="symbol-pixi-workbench"
          :ir="editableIR"
          :mode="renderedCanvasMode"
          :selected-element-id="selectedElementId"
          @select-element="selectElement"
          @translate-element="translateElement"
        />

        <SchematicCanvas
          v-else-if="canRenderSchematicCanvas"
          key="schematic-pixi-workbench"
          :ir="schematicIR"
          mode="editor"
          :file-name="SCHEMATIC_FILE_NAME"
          :kicad-version="KICAD_WORKSHEET_VERSION"
          :selected-element-id="selectedSchematicElementId"
          @select-element="selectSchematicElement"
          @translate-element="translateSchematicElement"
        />
      </KeepAlive>
    </section>

    <aside v-if="renderedWorkbenchMode === 'symbol'" class="inspector">
      <div class="panel-title">符号数据</div>
      <dl class="metric-grid">
        <dt>单元</dt>
        <dd>{{ unitCount }}</dd>
        <dt>引脚</dt>
        <dd>{{ pinCount }}</dd>
        <dt>图元</dt>
        <dd>{{ graphicCount }}</dd>
        <dt>属性</dt>
        <dd>{{ symbol?.properties.length ?? 0 }}</dd>
      </dl>

      <div class="panel-title">可见属性</div>
      <ul class="property-list">
        <li v-for="property in visibleProperties" :key="property.id">
          <span>{{ displayPropertyKey(property.key) }}</span>
          <strong>{{ property.value }}</strong>
        </li>
      </ul>

      <div class="panel-title">当前选择</div>
      <p class="selected-element">{{ selectedElement?.id ?? '未选中元素' }}</p>

      <div class="panel-title">符号配置</div>
      <form v-if="selectedProperty" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>属性键</span>
          <input type="text" :value="displayPropertyKey(selectedProperty.key)" disabled>
        </label>
        <label class="editor-field">
          <span>属性值</span>
          <input type="text" :value="selectedProperty.value" @input="updateSelectedValue">
        </label>
      </form>

      <form v-else-if="selectedTextGraphic" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>文本</span>
          <input type="text" :value="selectedTextGraphic.ast.value" @input="updateSelectedValue">
        </label>
      </form>

      <form v-else-if="selectedGraphic" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>图元类型</span>
          <input type="text" :value="displayGraphicKind(selectedGraphic.kind)" disabled>
        </label>
        <label class="editor-field">
          <span>线宽 mm</span>
          <input
            type="number"
            min="0"
            step="0.01"
            :value="selectedGraphic.ast.stroke?.width ?? 0"
            @input="updateGraphicStrokeWidth"
          >
        </label>
      </form>

      <form v-else-if="selectedPin" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>名称</span>
          <input type="text" :value="selectedPin.name ?? ''" @input="updatePinName">
        </label>
        <label class="editor-field">
          <span>编号</span>
          <input type="text" :value="selectedPin.number ?? ''" @input="updatePinNumber">
        </label>
        <label class="editor-field">
          <span>电气类型</span>
          <select :value="selectedPin.electricalType" @change="updatePinElectricalType">
            <option v-for="type in PIN_ELECTRICAL_TYPES" :key="type.value" :value="type.value">
              {{ type.label }}
            </option>
          </select>
        </label>
        <label class="editor-field">
          <span>图形样式</span>
          <select :value="selectedPin.graphicStyle" @change="updatePinGraphicStyle">
            <option v-for="style in PIN_GRAPHIC_STYLES" :key="style.value" :value="style.value">
              {{ style.label }}
            </option>
          </select>
        </label>
        <label class="editor-field">
          <span>长度 mm</span>
          <input type="number" min="0" step="0.01" :value="selectedPin.length ?? 0" @input="updatePinLength">
        </label>
        <label class="editor-check">
          <input type="checkbox" :checked="selectedPin.hidden === true" @change="updatePinHidden">
          <span>隐藏引脚</span>
        </label>
      </form>

      <p v-else class="editor-empty">未选择可编辑元素</p>

      <div class="panel-title">架构</div>
      <p class="note">
        Vue 3 管理工作台界面，PixiJS 只消费 Symbol IR 进行画布投影。解析、语义和导出仍以 TypeScript IR 为唯一真相。
      </p>
    </aside>

    <aside v-else class="inspector">
      <div class="panel-title">原理图数据</div>
      <dl class="metric-grid">
        <dt>器件</dt>
        <dd>{{ schematicSymbolCount }}</dd>
        <dt>导线</dt>
        <dd>{{ schematicWireCount }}</dd>
        <dt>结点</dt>
        <dd>{{ schematicJunctionCount }}</dd>
        <dt>库符号</dt>
        <dd>{{ schematicIR.libSymbols.length }}</dd>
      </dl>

      <div class="panel-title">当前选择</div>
      <p class="selected-element">{{ selectedSchematicElement?.id ?? '未选中元素' }}</p>
      <p v-if="schematicEditDiagnostics" class="diagnostic-panel">{{ schematicEditDiagnostics }}</p>
      <p v-else-if="unsupportedSchematicSelection" class="diagnostic-panel">{{ unsupportedSchematicSelection }}</p>
      <dl v-if="selectedSchematicElement" class="selection-grid">
        <dt>类型</dt>
        <dd>{{ selectedSchematicElement.kind }}</dd>
        <dt>投影</dt>
        <dd>{{ renderProjectionLabel }}</dd>
      </dl>

      <div class="panel-title">原理图编辑</div>
      <form v-if="selectedSchematicSymbol" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>库符号</span>
          <input type="text" :value="selectedSchematicSymbol.libId" disabled>
        </label>
        <div class="endpoint-grid">
          <label class="editor-field">
            <span>X mm</span>
            <input
              type="number"
              step="0.01"
              :value="selectedSchematicSymbol.at?.x ?? 0"
              @input="updateSchematicSymbolCoordinate('x', $event)"
            >
          </label>
          <label class="editor-field">
            <span>Y mm</span>
            <input
              type="number"
              step="0.01"
              :value="selectedSchematicSymbol.at?.y ?? 0"
              @input="updateSchematicSymbolCoordinate('y', $event)"
            >
          </label>
        </div>
        <label
          v-for="property in selectedSchematicProperties"
          :key="property.id"
          class="editor-field"
        >
          <span>{{ displayPropertyKey(property.key) }}{{ property.hidden ? '（隐藏）' : '' }}</span>
          <input
            type="text"
            :value="property.value"
            @input="updateSchematicPropertyValue(property.id, $event)"
          >
        </label>
      </form>

      <form v-else-if="selectedSchematicPolyline" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>线段类型</span>
          <input type="text" :value="selectedSchematicPolyline.kind" disabled>
        </label>
        <div
          v-for="endpoint in selectedSchematicPolylineEndpoints"
          :key="endpoint.index"
          class="endpoint-editor"
        >
          <span class="endpoint-title">{{ endpoint.label }} #{{ endpoint.index }}</span>
          <div class="endpoint-grid">
            <label class="editor-field">
              <span>X mm</span>
              <input
                type="number"
                step="0.01"
                :value="endpoint.point.x"
                @input="updateSchematicPolylinePoint(selectedSchematicPolyline.kind, selectedSchematicPolyline.item.id, endpoint.index, endpoint.point, 'x', $event)"
              >
            </label>
            <label class="editor-field">
              <span>Y mm</span>
              <input
                type="number"
                step="0.01"
                :value="endpoint.point.y"
                @input="updateSchematicPolylinePoint(selectedSchematicPolyline.kind, selectedSchematicPolyline.item.id, endpoint.index, endpoint.point, 'y', $event)"
              >
            </label>
          </div>
        </div>
      </form>

      <form v-else-if="selectedSchematicLabel" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>标签文本</span>
          <input type="text" :value="selectedSchematicLabel.item.text" @input="updateSelectedSchematicLabelValue">
        </label>
        <div class="endpoint-grid">
          <label class="editor-field">
            <span>X mm</span>
            <input
              type="number"
              step="0.01"
              :value="selectedSchematicLabel.item.at?.x ?? 0"
              @input="updateSelectedSchematicLabelCoordinate('x', $event)"
            >
          </label>
          <label class="editor-field">
            <span>Y mm</span>
            <input
              type="number"
              step="0.01"
              :value="selectedSchematicLabel.item.at?.y ?? 0"
              @input="updateSelectedSchematicLabelCoordinate('y', $event)"
            >
          </label>
        </div>
      </form>

      <form v-else-if="selectedSchematicPointNode" class="element-editor" @submit.prevent>
        <label class="editor-field">
          <span>节点类型</span>
          <input type="text" :value="selectedSchematicPointNode.kind" disabled>
        </label>
        <div class="endpoint-grid">
          <label class="editor-field">
            <span>X mm</span>
            <input
              type="number"
              step="0.01"
              :value="selectedSchematicPointNode.item.at?.x ?? 0"
              @input="updateSelectedSchematicPointNodeCoordinate('x', $event)"
            >
          </label>
          <label class="editor-field">
            <span>Y mm</span>
            <input
              type="number"
              step="0.01"
              :value="selectedSchematicPointNode.item.at?.y ?? 0"
              @input="updateSelectedSchematicPointNodeCoordinate('y', $event)"
            >
          </label>
        </div>
      </form>

      <p v-else class="editor-empty">选择符号实例、wire、bus、label、junction 或 no_connect 后可编辑。</p>

      <div class="panel-title">渲染范围</div>
      <dl class="selection-grid">
        <dt>总线</dt>
        <dd>{{ schematicIR.buses.length }}</dd>
        <dt>网络标签</dt>
        <dd>{{ schematicIR.labels.length + schematicIR.globalLabels.length + schematicIR.hierarchicalLabels.length }}</dd>
        <dt>层级图纸</dt>
        <dd>{{ schematicIR.sheets.length }}</dd>
        <dt>未连接标记</dt>
        <dd>{{ schematicIR.noConnects.length }}</dd>
      </dl>

      <div class="panel-title">架构</div>
      <p class="note">
        原理图预览只消费 Schematic IR。PixiJS 和 SVG 共用布局坐标，选择态仅记录稳定元素 id，不反向修改 KiCad 数据。
      </p>
    </aside>
  </main>

  <a-modal
    v-model:open="isTextImportOpen"
    title="粘贴 GSch 符号库文本"
    wrap-class-name="gsch-text-modal"
    :width="720"
    @cancel="closeTextImportDialog"
  >
    <form class="gsch-text-form" @submit.prevent="submitTextImport">
      <label class="gsch-text-field">
        <span>来源文件名</span>
        <input
          v-model="textImportFilename"
          class="gsch-text-input"
          type="text"
          placeholder="例如 4xxx 或 74xGxx"
        >
      </label>
      <label class="gsch-text-field">
        <span>GSch 文本</span>
        <textarea
          v-model="textImportContent"
          class="gsch-text-textarea"
          placeholder="粘贴以 (gsch_symbol_lib ...) 开头的符号库文本"
        />
      </label>
    </form>
    <template #footer>
      <div class="gsch-text-actions">
        <a-button type="primary" :disabled="textImportContent.trim().length === 0" @click="submitTextImport">
          导入文本
        </a-button>
        <a-button @click="closeTextImportDialog">关闭</a-button>
      </div>
    </template>
  </a-modal>

  <a-modal
    v-model:open="isGschExportPreviewOpen"
    title="GSch 文本导出预览"
    wrap-class-name="gsch-text-modal"
    :width="720"
  >
    <div v-if="gschExportPreview" class="gsch-export-preview">
      <p class="gsch-preview-metadata">
        {{ gschExportPreview.filename }} · {{ gschExportPreview.mimeType }} · {{ gschExportPreview.sizeBytes }} bytes
      </p>
      <label class="gsch-text-field">
        <span>GSch 符号库导出文本</span>
        <textarea
          class="gsch-text-textarea"
          readonly
          :value="gschExportPreview?.content ?? ''"
        />
      </label>
    </div>
    <div v-else class="gsch-preview-empty">
      <h2>暂无 GSch 文本</h2>
      <p>请先生成 GSch 文本预览，或导入支持的符号库后再复制/下载。</p>
    </div>
    <template #footer>
      <div class="gsch-text-actions">
        <a-button type="primary" @click="copyGschExportText">
          <template #icon>
            <CopyOutlined />
          </template>
          复制文本
        </a-button>
        <a-button @click="downloadGschExportPreview">
          <template #icon>
            <DownloadOutlined />
          </template>
          下载 GSch
        </a-button>
        <a-button @click="isGschExportPreviewOpen = false">关闭</a-button>
      </div>
    </template>
  </a-modal>
</template>
