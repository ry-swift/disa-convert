import type { Component } from 'vue';
import { h } from 'vue';
import {
  AppstoreOutlined,
  BranchesOutlined,
  DesktopOutlined,
  EditOutlined,
  EyeOutlined,
  FileImageOutlined
} from '@ant-design/icons-vue';
import type { SymbolCanvasMode } from '../pixi/SymbolCanvas.js';
import { SYMBOL_EXPORT_FORMATS, SYMBOL_IMPORT_ACCEPT, type SymbolExportTarget } from '../symbol-workbench/symbol-format-registry.js';

export { SYMBOL_IMPORT_ACCEPT };

export const SCHEMATIC_FILE_NAME = 'MY-STM32.kicad_sch';
export const KICAD_WORKSHEET_VERSION = '10.0.1';

export const WORKBENCH_MODES = [
  { key: 'symbol', label: '符号' },
  { key: 'schematic', label: '原理图' }
] as const;

export const SYMBOL_EXPORT_TARGETS = SYMBOL_EXPORT_FORMATS.map((format) => ({
  key: format.target,
  label: format.label
})) as readonly { readonly key: SymbolExportTarget; readonly label: string }[];

export const SCHEMATIC_EXPORT_TARGETS = [
  { key: 'schematic-kicad', label: '.kicad_sch' },
  { key: 'schematic-json', label: 'JSON' },
  { key: 'schematic-svg', label: 'SVG' }
] as const;

export const PIN_ELECTRICAL_TYPES = [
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

export const PIN_GRAPHIC_STYLES = [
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

export type WorkbenchMode = (typeof WORKBENCH_MODES)[number]['key'];
export type SchematicRenderMode = 'pixi' | 'svg';
export type ExportTarget = SymbolExportTarget | (typeof SCHEMATIC_EXPORT_TARGETS)[number]['key'];

export type SegmentedControlOption<TValue extends string> = {
  readonly value: TValue;
  readonly label: ReturnType<typeof h>;
  readonly title: string;
  readonly className?: string;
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

export const WORKBENCH_MODE_OPTIONS: readonly SegmentedControlOption<WorkbenchMode>[] = [
  { value: 'symbol', label: segmentedLabel(AppstoreOutlined, '符号库'), title: '符号库工作台' },
  { value: 'schematic', label: segmentedLabel(BranchesOutlined, '原理图'), title: '原理图工作台' }
];

export const SYMBOL_VIEW_MODE_OPTIONS: readonly SegmentedControlOption<SymbolCanvasMode>[] = [
  { value: 'editor', label: segmentedLabel(EditOutlined, '编辑'), title: 'PixiJS 可编辑画布' },
  { value: 'kicad-svg', label: segmentedLabel(FileImageOutlined, 'SVG'), title: 'KiCad SVG 投影' }
];

export const SCHEMATIC_VIEW_MODE_OPTIONS: readonly SegmentedControlOption<SchematicRenderMode>[] = [
  { value: 'pixi', label: segmentedLabel(DesktopOutlined, '画布'), title: 'PixiJS 原理图画布' },
  { value: 'svg', label: segmentedLabel(EyeOutlined, 'SVG'), title: 'SVG 原理图投影' }
];
