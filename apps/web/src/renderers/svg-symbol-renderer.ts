import type {
  SymbolIR,
  SymbolLibraryIR
} from '@kicad-interop/sdk';
import {
  escapeText,
  formatNumber,
  indentLines,
  svgOpen
} from './svg-utils.js';
import { createSymbolLayout } from './symbol-layout.js';
import { renderGraphic } from './svg-symbol-renderer-graphics.js';
import { renderPin, renderProperty } from './svg-symbol-renderer-elements.js';
import { createViewport, normalizeOptions, renderBackground } from './svg-symbol-renderer-options.js';
import type { SvgSymbolElementRenderOptions, SvgSymbolRenderOptions, SvgViewport } from './svg-symbol-renderer-types.js';

export type {
  NormalizedSvgOptions,
  SvgPoint,
  SvgPointTransform,
  SvgSymbolElementRenderOptions,
  SvgSymbolRenderOptions,
  SvgSymbolTheme,
  SvgViewport
} from './svg-symbol-renderer-types.js';

// Symbol IR -> SVG 字符串：
// SVG 只是只读投影，所有 KiCad 业务语义仍然来自 SymbolLibraryIR。
// 坐标在这里统一从 KiCad mm 世界坐标转换到 SVG viewBox 坐标，保证输出可快照测试。
/**
 * 将符号库 IR 渲染为独立 SVG 文本。
 *
 * @param library SymbolLibraryIR 是唯一业务输入，renderer 不读取 CST 或 DOM 状态。
 * @param options 控制隐藏项、pin 文本显示、主题和边距。
 * @returns 可直接预览或下载的 SVG 字符串。
 */
export function renderSymbolLibraryToSvg(
  library: SymbolLibraryIR,
  options: SvgSymbolRenderOptions = {}
): string {
  const normalized = normalizeOptions(options);
  const layout = createSymbolLayout(library);
  const viewport = createViewport(layout.bounds, normalized.paddingMm);
  const symbol = layout.symbol;
  const body = layout.graphics
    .map((item) => renderGraphic(item.graphic.ast, viewport, normalized))
    .filter(Boolean);
  const pins = layout.pins
    .flatMap((item) => renderPin(item.pin, symbol, viewport, normalized))
    .filter(Boolean);
  const properties = layout.labels
    .map((item) => renderProperty(item.property, viewport, normalized))
    .filter(Boolean);
  const viewBox = [viewport.minX, viewport.minY, viewport.width, viewport.height].map(formatNumber).join(' ');

  return [
    svgOpen('svg', [
      ['xmlns', 'http://www.w3.org/2000/svg'],
      ['width', `${formatNumber(viewport.width)}mm`],
      ['height', `${formatNumber(viewport.height)}mm`],
      ['viewBox', viewBox],
      ['role', 'img'],
      ['aria-label', symbol.name],
      ['data-kicad-renderer', 'symbol-ir-svg']
    ]),
    `  <title>${escapeText(symbol.name)}</title>`,
    renderBackground(viewport, normalized),
    '  <g data-layer="symbol-body">',
    indentLines(body, 4),
    '  </g>',
    '  <g data-layer="pins">',
    indentLines(pins, 4),
    '  </g>',
    '  <g data-layer="properties">',
    indentLines(properties, 4),
    '  </g>',
    '</svg>'
  ].filter((line) => line !== '').join('\n');
}
// Schematic renderer 需要把 embedded SymbolIR 放入原理图 instance transform 中。
// 这个窄 helper 复用当前 symbol SVG 的图元、pin 和属性绘制逻辑，但不生成独立 <svg> 根。
/**
 * 渲染单个 symbol 的 SVG 元素片段，供 schematic 实例嵌入复用。
 */
export function renderSymbolToSvgElements(
  symbol: SymbolIR,
  options: SvgSymbolElementRenderOptions = {}
): readonly string[] {
  const normalized = normalizeOptions(options);
  const viewport: SvgViewport = {
    minX: 0,
    minY: 0,
    width: 1,
    height: 1,
    transform: options.transform ?? ((point) => ({ x: point.x, y: -point.y }))
  };
  const units = options.units ?? symbol.units;
  const graphics = units
    .flatMap((unit) => unit.graphics)
    .map((item) => renderGraphic(item.ast, viewport, normalized))
    .filter(Boolean);
  const pins = units
    .flatMap((unit) => unit.pins)
    .flatMap((pin) => renderPin(pin, symbol, viewport, normalized))
    .filter(Boolean);
  const properties = options.includeProperties === false
    ? []
    : symbol.properties
      .map((property) => renderProperty(property, viewport, normalized))
      .filter(Boolean);

  return [...graphics, ...pins, ...properties];
}
