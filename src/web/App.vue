<script setup lang="ts">
import type { Component } from 'vue';
import { computed, h, ref } from 'vue';
import {
  AppstoreOutlined,
  BranchesOutlined,
  DesktopOutlined,
  DownloadOutlined,
  DownOutlined,
  EditOutlined,
  EyeOutlined,
  FileImageOutlined,
  FileTextOutlined,
  UploadOutlined
} from '@ant-design/icons-vue';
import {
  applySchematicEditCommand,
  materializeKicadSymbolLibraryFromIR,
  materializeKicadSchematicFromIR,
  parseKicadSchematic,
  SchematicEditError,
  toSchematicIR,
  translateSymbolElementIR,
  updateSymbolElementIR,
  type EditableSymbolElementPatch,
  type EditableSymbolElementRef,
  type EditableSchematicElementKind,
  type GraphicItemIR,
  type KicadGraphicItemAst,
  type KicadSchematic,
  type KicadAt,
  type KicadPoint,
  type SchematicIR,
  type SymbolLibraryIR
} from '../kicad/index.js';
import { useKicadSymbolExport } from './composables/use-kicad-symbol-export.js';
import { parseDisaSymbolImportContent } from './export/kicad-symbol-export.js';
import { SchematicCanvas, type SchematicElementSelectEvent, type SchematicElementTranslateEvent } from './pixi/SchematicCanvas.js';
import { SymbolCanvas, type SymbolCanvasMode, type SymbolElementTranslateEvent } from './pixi/SymbolCanvas.js';
import { renderSchematicToSvg } from './render/svg-schematic-renderer.js';
import { renderSymbolLibraryToSvg } from './render/svg-symbol-renderer.js';
import { tlp250IR, tlp250Library } from './sample/tlp250.js';
import myStm32SchematicSource from '../../MY-STM32/MY-STM32.kicad_sch?raw';

const SCHEMATIC_FILE_NAME = 'MY-STM32.kicad_sch';
const KICAD_WORKSHEET_VERSION = '10.0.1';
const WORKBENCH_MODES = [
  { key: 'symbol', label: '符号' },
  { key: 'schematic', label: '原理图' }
] as const;
const SYMBOL_EXPORT_TARGETS = [
  { key: 'symbol-kicad', label: '.kicad_sym' },
  { key: 'symbol-disa-xml', label: '.xml.dsym' },
  { key: 'symbol-json', label: 'JSON' },
  { key: 'symbol-disa-json', label: '.json.dsym' },
  { key: 'symbol-svg', label: 'SVG' }
] as const;
const SCHEMATIC_EXPORT_TARGETS = [
  { key: 'schematic-kicad', label: '.kicad_sch' },
  { key: 'schematic-json', label: 'JSON' },
  { key: 'schematic-svg', label: 'SVG' }
] as const;

const PIN_ELECTRICAL_TYPES = [
  { value: 'input', label: '输入' },
  { value: 'output', label: '输出' },
  { value: 'bidirectional', label: '双向' },
  { value: 'tri_state', label: '三态' },
  { value: 'passive', label: '无源' },
  { value: 'free', label: '自由' },
  { value: 'unspecified', label: '未指定' },
  { value: 'power_in', label: '电源输入' },
  { value: 'power_out', label: '电源输出' },
  { value: 'open_collector', label: '开集电极' },
  { value: 'open_emitter', label: '开射极' },
  { value: 'no_connect', label: '未连接' }
] as const;

const PIN_GRAPHIC_STYLES = [
  { value: 'line', label: '直线' },
  { value: 'inverted', label: '反相' },
  { value: 'clock', label: '时钟' },
  { value: 'inverted_clock', label: '反相时钟' },
  { value: 'input_low', label: '低有效输入' },
  { value: 'clock_low', label: '低有效时钟' },
  { value: 'output_low', label: '低有效输出' },
  { value: 'edge_clock_high', label: '高沿时钟' },
  { value: 'non_logic', label: '非逻辑' }
] as const;

type TextGraphicIR = GraphicItemIR & {
  readonly kind: 'text';
  readonly ast: Extract<KicadGraphicItemAst, { readonly kind: 'text' }>;
};
type WorkbenchMode = (typeof WORKBENCH_MODES)[number]['key'];
type SchematicRenderMode = 'pixi' | 'svg';
type ExportTarget = (typeof SYMBOL_EXPORT_TARGETS)[number]['key'] | (typeof SCHEMATIC_EXPORT_TARGETS)[number]['key'];
type SchematicAxis = 'x' | 'y';
type SegmentedControlOption<TValue extends string> = {
  readonly value: TValue;
  readonly label: ReturnType<typeof h>;
  readonly title: string;
};

/**
 * 构造 Ant Design segmented control 的图标+文字标签。
 */
function segmentedLabel(icon: Component, label: string): ReturnType<typeof h> {
  return h('span', { class: 'segmented-label' }, [
    h(icon, { class: 'segmented-label__icon' }),
    h('span', { class: 'segmented-label__text' }, label)
  ]);
}

const WORKBENCH_MODE_OPTIONS: readonly SegmentedControlOption<WorkbenchMode>[] = [
  { value: 'symbol', label: segmentedLabel(AppstoreOutlined, '符号库'), title: '符号库工作台' },
  { value: 'schematic', label: segmentedLabel(BranchesOutlined, '原理图'), title: '原理图工作台' }
];
const SYMBOL_VIEW_MODE_OPTIONS: readonly SegmentedControlOption<SymbolCanvasMode>[] = [
  { value: 'editor', label: segmentedLabel(EditOutlined, '编辑'), title: 'PixiJS 可编辑画布' },
  { value: 'kicad-svg', label: segmentedLabel(FileImageOutlined, 'SVG'), title: 'KiCad SVG 投影' }
];
const SCHEMATIC_VIEW_MODE_OPTIONS: readonly SegmentedControlOption<SchematicRenderMode>[] = [
  { value: 'pixi', label: segmentedLabel(DesktopOutlined, '画布'), title: 'PixiJS 原理图画布' },
  { value: 'svg', label: segmentedLabel(EyeOutlined, 'SVG'), title: 'SVG 原理图投影' }
];

const workbenchMode = ref<WorkbenchMode>('symbol');
const canvasMode = ref<SymbolCanvasMode>('editor');
const schematicRenderMode = ref<SchematicRenderMode>('pixi');
const exportTarget = ref<ExportTarget>('symbol-kicad');
const editableIR = ref<SymbolLibraryIR>(tlp250IR);
const disaImportInput = ref<HTMLInputElement>();
const disaImportStatus = ref('');
const schematicDocument: KicadSchematic = parseKicadSchematic(myStm32SchematicSource);
const editableSchematicIR = ref<SchematicIR>(toSchematicIR(schematicDocument));
const selectedElement = ref<EditableSymbolElementRef>();
const selectedSchematicElement = ref<SchematicElementSelectEvent>();
const schematicEditDiagnostics = ref('');
const {
  exportStatus,
  exportLibrary,
  exportJson,
  exportDisaJson,
  exportDisaXml,
  exportSvg,
  exportSchematic,
  exportSchematicJson,
  exportSchematicSvg
} = useKicadSymbolExport();
const symbol = computed(() => editableIR.value.symbols[0]);
const schematicIR = computed<SchematicIR>(() => editableSchematicIR.value);
const selectedElementId = computed(() => selectedElement.value?.id ?? '');
const selectedSchematicElementId = computed(() => selectedSchematicElement.value?.id ?? '');
const svgPreviewMarkup = computed(() => renderSymbolLibraryToSvg(editableIR.value));
const schematicSvgPreviewMarkup = computed(() => renderSchematicToSvg(schematicIR.value, {
  fileName: SCHEMATIC_FILE_NAME,
  kicadVersion: KICAD_WORKSHEET_VERSION
}));
const renderProjectionLabel = computed(() => {
  if (workbenchMode.value === 'schematic') {
    return schematicRenderMode.value === 'svg' ? 'SVG 投影' : 'PixiJS 画布';
  }
  return canvasMode.value === 'kicad-svg' ? 'SVG 投影' : 'PixiJS 投影';
});
const exportTargets = computed(() => workbenchMode.value === 'symbol' ? SYMBOL_EXPORT_TARGETS : SCHEMATIC_EXPORT_TARGETS);
const exportButtonLabel = computed(() => exportTarget.value.endsWith('svg') ? '导出 SVG' : '导出');
const commandStatus = computed(() => disaImportStatus.value || exportStatus.value);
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

/**
 * 导出当前编辑态物化后的 KiCad 符号库文件。
 */
function exportCurrentLibrary(): void {
  exportLibrary(materializeKicadSymbolLibraryFromIR(tlp250Library, editableIR.value));
}

// JSON 导出不经过 KiCad AST 物化，确保文件内容反映当前 Web 编辑态 IR。
/**
 * 导出当前 SymbolLibraryIR JSON 快照。
 */
function exportCurrentJson(): void {
  exportJson(editableIR.value);
}

/**
 * 导出当前 SymbolLibraryIR 的 DISA SymbolPackage JSON DSYM。
 */
function exportCurrentDisaJson(): void {
  exportDisaJson(editableIR.value);
}

/**
 * 导出当前 SymbolLibraryIR 的 DISA SymbolPackage XML DSYM。
 */
function exportCurrentDisaXml(): void {
  exportDisaXml(editableIR.value);
}

/**
 * 导出当前 SymbolLibraryIR 的 SVG 投影。
 */
function exportCurrentSvg(): void {
  exportSvg(editableIR.value);
}

/**
 * 根据当前工作台和选择的目标分派到对应导出动作。
 */
function exportCurrentTarget(): void {
  disaImportStatus.value = '';
  switch (exportTarget.value) {
    case 'symbol-kicad':
      exportCurrentLibrary();
      break;
    case 'symbol-disa-xml':
      exportCurrentDisaXml();
      break;
    case 'symbol-json':
      exportCurrentJson();
      break;
    case 'symbol-disa-json':
      exportCurrentDisaJson();
      break;
    case 'symbol-svg':
      exportCurrentSvg();
      break;
    case 'schematic-kicad':
      try {
        schematicEditDiagnostics.value = '';
        exportSchematic(materializeKicadSchematicFromIR(schematicDocument, editableSchematicIR.value), {
          filename: SCHEMATIC_FILE_NAME
        });
      } catch (error) {
        handleSchematicEditError(error);
      }
      break;
    case 'schematic-json':
      exportSchematicJson(schematicIR.value, { filename: SCHEMATIC_FILE_NAME });
      break;
    case 'schematic-svg':
      exportSchematicSvg(schematicIR.value, {
        filename: SCHEMATIC_FILE_NAME,
        fileName: SCHEMATIC_FILE_NAME,
        kicadVersion: KICAD_WORKSHEET_VERSION
      });
      break;
  }
}

/**
 * 打开 DISA DSYM 文件选择器。
 */
function openDisaImportDialog(): void {
  disaImportInput.value?.click();
}

/**
 * 导入 `.xml.dsym` / `.json.dsym`，仅在无阻断诊断时替换当前符号库状态。
 */
async function importDisaFile(event: Event): Promise<void> {
  const input = event.target as HTMLInputElement;
  const file = input.files?.[0];
  input.value = '';
  if (!file) {
    return;
  }

  try {
    const payload = parseDisaSymbolImportContent(await file.text(), file.name);
    const blocking = payload.diagnostics.find((diagnostic) => diagnostic.severity === 'blocking');
    if (blocking) {
      disaImportStatus.value = `导入失败：${blocking.message}`;
      return;
    }

    editableIR.value = payload.library;
    workbenchMode.value = 'symbol';
    canvasMode.value = 'editor';
    selectedElement.value = undefined;
    exportTarget.value = 'symbol-disa-xml';
    disaImportStatus.value = `已导入 DISA 符号库：${payload.symbolCount} 个 symbol，${payload.diagnostics.length} 条诊断`;
  } catch (error) {
    const message = error instanceof Error ? error.message : '未知错误';
    disaImportStatus.value = `导入失败：${message}`;
    console.error('[DISA SymbolPackage Import] failed', error);
  }
}

/**
 * 切换符号画布模式，并清除当前符号选择态。
 */
function setCanvasMode(mode: SymbolCanvasMode): void {
  canvasMode.value = mode;
  selectedElement.value = undefined;
}

/**
 * 切换符号/原理图工作台，并恢复该工作台的默认可交互视图。
 */
function setWorkbenchMode(mode: WorkbenchMode): void {
  workbenchMode.value = mode;
  // 工作台按钮承担“回到该工作台可交互默认视图”的语义：
  // 否则在“符号 + SVG 预览”或“原理图 + SVG 投影”下再次点击当前工作台按钮时，
  // 只会重复写入相同 workbenchMode，用户会看到页面没有任何变化。
  if (mode === 'symbol') {
    canvasMode.value = 'editor';
    exportTarget.value = 'symbol-kicad';
  } else {
    schematicRenderMode.value = 'pixi';
    exportTarget.value = 'schematic-kicad';
  }
  selectedElement.value = undefined;
  selectedSchematicElement.value = undefined;
}

/**
 * 切换原理图渲染模式，并清除原理图选择态。
 */
function setSchematicRenderMode(mode: SchematicRenderMode): void {
  schematicRenderMode.value = mode;
  selectedSchematicElement.value = undefined;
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
  applySchematicCommand({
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
  editableIR.value = translateSymbolElementIR(editableIR.value, event.ref, event.deltaMm);
  selectedElement.value = event.ref;
}

/**
 * 对当前选中元素应用 Inspector 表单补丁。
 */
function updateSelectedElement(patch: EditableSymbolElementPatch): void {
  if (!selectedElement.value) {
    return;
  }
  editableIR.value = updateSymbolElementIR(editableIR.value, selectedElement.value, patch);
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
function applySchematicCommand(command: Parameters<typeof applySchematicEditCommand>[1]): void {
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
  applySchematicCommand({
    type: 'update',
    ref: { kind: 'symbol-instance', id: target.id },
    patch: { at: updateAtAxis(target.at, axis, value) }
  });
}

/**
 * 更新 schematic symbol instance property 值，包含隐藏属性。
 */
function updateSchematicPropertyValue(propertyId: string, event: Event): void {
  applySchematicCommand({
    type: 'update',
    ref: { kind: 'property', id: propertyId },
    patch: { value: formValue(event) }
  });
}

/**
 * 更新选中 wire/bus 的指定端点坐标。
 */
function updateSchematicPolylinePoint(
  kind: Extract<EditableSchematicElementKind, 'wire' | 'bus'>,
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
  applySchematicCommand({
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
  applySchematicCommand({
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
  applySchematicCommand({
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
  applySchematicCommand({
    type: 'update',
    ref: { kind: target.kind, id: target.item.id },
    patch: { at: updateAtAxis(target.item.at, axis, value) }
  });
}

/**
 * 把命令层诊断转换为用户可读文本；未知异常继续抛出以暴露真正程序错误。
 */
function handleSchematicEditError(error: unknown): void {
  if (error instanceof SchematicEditError) {
    schematicEditDiagnostics.value = error.diagnostics
      .map((diagnostic) => `${diagnostic.code}: ${diagnostic.message}`)
      .join('；');
    console.error('[KiCad Schematic Edit] blocked', error);
    return;
  }
  throw error;
}

/**
 * 从原生表单事件中安全读取字符串值。
 */
function formValue(event: Event): string {
  const target = event.target;
  if (target instanceof HTMLInputElement || target instanceof HTMLSelectElement || target instanceof HTMLTextAreaElement) {
    return target.value;
  }
  return '';
}

/**
 * 从原生输入事件中读取有限数值。
 */
function numericFormValue(event: Event): number | undefined {
  const value = Number(formValue(event));
  return Number.isFinite(value) ? value : undefined;
}

/**
 * 从原生 checkbox 事件中安全读取 checked 状态。
 */
function checkedValue(event: Event): boolean {
  const target = event.target;
  return target instanceof HTMLInputElement ? target.checked : false;
}

/**
 * 更新二维点某一坐标轴。
 */
function updatePointAxis(point: KicadPoint, axis: SchematicAxis, value: number): KicadPoint {
  return axis === 'x'
    ? { ...point, x: value }
    : { ...point, y: value };
}

/**
 * 更新 KiCad at 某一坐标轴，旋转角保持原值。
 */
function updateAtAxis(at: KicadAt, axis: SchematicAxis, value: number): KicadAt {
  return {
    ...at,
    ...updatePointAxis(at, axis, value)
  };
}

/**
 * 将 KiCad property key 映射为界面中文标签。
 */
function displayPropertyKey(key: string): string {
  switch (key) {
    case 'Reference':
      return '位号';
    case 'Value':
      return '器件值';
    case 'Footprint':
      return '封装';
    case 'Datasheet':
      return '数据手册';
    case 'Description':
      return '描述';
    case 'ki_keywords':
      return '关键词';
    case 'ki_fp_filters':
      return '封装过滤';
    default:
      return key;
  }
}

/**
 * 将 KiCad 图元 kind 映射为界面中文标签。
 */
function displayGraphicKind(kind: string): string {
  switch (kind) {
    case 'rectangle':
      return '矩形';
    case 'polyline':
      return '折线';
    case 'circle':
      return '圆';
    case 'arc':
      return '圆弧';
    case 'bezier':
      return '贝塞尔曲线';
    case 'text':
      return '文本';
    default:
      return kind;
  }
}

/**
 * 判断当前图元是否为文本图元，并收窄其 AST 类型。
 */
function isTextGraphicIR(graphic: GraphicItemIR | undefined): graphic is TextGraphicIR {
  return graphic?.kind === 'text' && graphic.ast.kind === 'text';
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
                  :options="WORKBENCH_MODE_OPTIONS"
                  size="small"
                />
              </a-tooltip>

              <div class="view-mode-control" aria-label="当前工作台视图">
                <span class="view-mode-prefix">视图</span>
                <a-tooltip title="切换当前工作台的画布和 SVG 投影">
                  <a-segmented
                    v-if="workbenchMode === 'symbol'"
                    v-model:value="activeSymbolCanvasMode"
                    class="toolbar-segmented view-segmented"
                    :options="SYMBOL_VIEW_MODE_OPTIONS"
                    size="small"
                  />
                  <a-segmented
                    v-else
                    v-model:value="activeSchematicRenderMode"
                    class="toolbar-segmented view-segmented"
                    :options="SCHEMATIC_VIEW_MODE_OPTIONS"
                    size="small"
                  />
                </a-tooltip>
              </div>
            </div>

            <span class="toolbar-divider" aria-hidden="true" />

            <a-button
              v-if="workbenchMode === 'symbol'"
              class="import-button"
              size="small"
              @click="openDisaImportDialog"
            >
              <template #icon>
                <UploadOutlined />
              </template>
              导入
            </a-button>
            <input
              ref="disaImportInput"
              type="file"
              accept=".xml.dsym,.json.dsym,.dsym,.xml,.json"
              style="display: none"
              @change="importDisaFile"
            >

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
              <a-button type="primary" class="export-button" size="small" @click="exportCurrentTarget">
                <template #icon>
                  <DownloadOutlined />
                </template>
                {{ exportButtonLabel }}
              </a-button>
            </div>

            <span v-if="commandStatus" class="export-status" aria-live="polite">
              <FileTextOutlined />
              {{ commandStatus }}
            </span>
          </div>
        </div>
      </header>

      <div
        v-if="workbenchMode === 'symbol' && canvasMode === 'kicad-svg'"
        class="svg-preview"
        aria-label="SVG KiCad symbol preview"
        v-html="svgPreviewMarkup"
      />

      <SymbolCanvas
        v-else-if="workbenchMode === 'symbol'"
        :ir="editableIR"
        :mode="canvasMode"
        :selected-element-id="selectedElementId"
        @select-element="selectElement"
        @translate-element="translateElement"
      />

      <div
        v-else-if="schematicRenderMode === 'svg'"
        class="schematic-svg-preview"
        aria-label="SVG KiCad schematic preview"
        v-html="schematicSvgPreviewMarkup"
      />

      <SchematicCanvas
        v-else
        :ir="schematicIR"
        mode="editor"
        :file-name="SCHEMATIC_FILE_NAME"
        :kicad-version="KICAD_WORKSHEET_VERSION"
        :selected-element-id="selectedSchematicElementId"
        @select-element="selectSchematicElement"
        @translate-element="translateSchematicElement"
      />
    </section>

    <aside v-if="workbenchMode === 'symbol'" class="inspector">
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
</template>
