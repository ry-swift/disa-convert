import { formatNumber, svgElement } from './svg-utils.js';
import type { SchematicViewport } from './schematic-layout.js';
import type {
  NormalizedSchematicOptions,
  SvgSchematicRenderOptions,
  SvgSchematicTheme
} from './svg-schematic-renderer-types.js';

const DEFAULT_THEME: SvgSchematicTheme = {
  background: 'none',
  wire: '#009600',
  bus: '#009600',
  grid: '#c8c8c8',
  label: '#006464',
  pageBorder: '#840000',
  sheetStroke: '#840000',
  sheetFill: '#ffffc2',
  missingSymbol: '#9b0000'
};

/**
 * 合并原理图 SVG renderer 选项与默认主题。
 */
export function normalizeOptions(options: SvgSchematicRenderOptions): NormalizedSchematicOptions {
  return {
    paddingMm: options.paddingMm ?? 0,
    includeHiddenProperties: options.includeHiddenProperties === true,
    ...(options.showPinNames !== undefined ? { showPinNames: options.showPinNames } : {}),
    ...(options.showPinNumbers !== undefined ? { showPinNumbers: options.showPinNumbers } : {}),
    fileName: options.fileName ?? 'MY-STM32.kicad_sch',
    kicadVersion: options.kicadVersion,
    sheetPath: options.sheetPath ?? '/',
    theme: {
      ...DEFAULT_THEME,
      ...(options.theme ?? {})
    }
  };
}

/**
 * 按主题渲染背景；背景为 none 时返回空片段。
 */
export function renderBackground(viewport: SchematicViewport, options: NormalizedSchematicOptions): string {
  if (options.theme.background === 'none') {
    return '';
  }
  return `  ${svgElement('rect', [
    ['data-layer', 'background'],
    ['x', formatNumber(viewport.minX)],
    ['y', formatNumber(viewport.minY)],
    ['width', formatNumber(viewport.width)],
    ['height', formatNumber(viewport.height)],
    ['fill', options.theme.background]
  ])}`;
}
