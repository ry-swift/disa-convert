import { formatNumber, svgElement } from './svg-utils.js';
import type {
  NormalizedSvgOptions,
  SvgSymbolRenderOptions,
  SvgSymbolTheme,
  SvgViewport
} from './svg-symbol-renderer-types.js';

const DEFAULT_THEME: SvgSymbolTheme = {
  symbolStroke: '#840000',
  bodyFill: '#ffffc2',
  propertyText: '#006464',
  pinText: '#a90000',
  hidden: '#b8b8b8',
  background: 'none'
};

const DEFAULT_PADDING_MM = 2.54;

/**
 * 合并 SVG renderer 选项并填充默认主题。
 */
export function normalizeOptions(options: SvgSymbolRenderOptions): NormalizedSvgOptions {
  return {
    paddingMm: options.paddingMm ?? DEFAULT_PADDING_MM,
    includeHiddenPins: options.includeHiddenPins === true,
    includeHiddenProperties: options.includeHiddenProperties === true,
    includeHiddenText: options.includeHiddenText === true,
    ...(options.showPinNames !== undefined ? { showPinNames: options.showPinNames } : {}),
    ...(options.showPinNumbers !== undefined ? { showPinNumbers: options.showPinNumbers } : {}),
    theme: {
      ...DEFAULT_THEME,
      ...(options.theme ?? {})
    }
  };
}

/**
 * 根据 KiCad mm bounds 创建 SVG viewBox，并统一执行符号坐标 Y 轴翻转。
 */
export function createViewport(bounds: { minX: number; minY: number; maxX: number; maxY: number }, paddingMm: number): SvgViewport {
  const contentWidth = Math.max(bounds.maxX - bounds.minX, 1);
  const contentHeight = Math.max(bounds.maxY - bounds.minY, 1);
  const minX = bounds.minX - paddingMm;
  const minY = -bounds.maxY - paddingMm;
  const width = contentWidth + paddingMm * 2;
  const height = contentHeight + paddingMm * 2;

  return {
    minX,
    minY,
    width,
    height,
    transform: (point) => ({
      x: point.x,
      y: -point.y
    })
  };
}

/**
 * 按主题渲染背景；`none` 时返回空片段。
 */
export function renderBackground(viewport: SvgViewport, options: NormalizedSvgOptions): string {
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
