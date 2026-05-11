import type {
  SchematicIR
} from '@kicad-interop/sdk';
import {
  createSchematicLayout,
  createSchematicViewport
} from './schematic-layout.js';
import {
  escapeText,
  formatNumber,
  svgOpen
} from './svg-utils.js';
import { renderBusEntry, renderJunction, renderLabel, renderNoConnect, renderPolyline, renderSheet, renderSymbols } from './svg-schematic-renderer-elements.js';
import { normalizeOptions, renderBackground } from './svg-schematic-renderer-options.js';
import { renderLayer, renderPage } from './svg-schematic-renderer-page.js';
import type { SvgSchematicRenderOptions } from './svg-schematic-renderer-types.js';

export type {
  NormalizedSchematicOptions,
  SvgSchematicRenderOptions,
  SvgSchematicTheme
} from './svg-schematic-renderer-types.js';

// Schematic IR -> SVG 字符串：
// SVG 是只读投影，所有业务身份来自 SchematicIR stable id，所有坐标变换来自 shared layout。
/**
 * 将 Schematic IR 渲染为独立 SVG 文本。
 *
 * @param ir 原理图业务 IR，包含稳定 ID 和已投影的库符号。
 * @param options 控制隐藏属性、pin 文本显示、worksheet 元信息和主题。
 * @returns 可预览或下载的原理图 SVG 字符串。
 */
export function renderSchematicToSvg(ir: SchematicIR, options: SvgSchematicRenderOptions = {}): string {
  const normalized = normalizeOptions(options);
  const layout = createSchematicLayout(ir);
  const viewport = createSchematicViewport(layout.bounds, { paddingMm: normalized.paddingMm });
  const viewBox = [viewport.minX, viewport.minY, viewport.width, viewport.height].map(formatNumber).join(' ');
  const title = ir.uuid ? `KiCad schematic ${ir.uuid}` : 'KiCad schematic';

  return [
    svgOpen('svg', [
      ['xmlns', 'http://www.w3.org/2000/svg'],
      ['width', `${formatNumber(viewport.width)}mm`],
      ['height', `${formatNumber(viewport.height)}mm`],
      ['viewBox', viewBox],
      ['role', 'img'],
      ['aria-label', title],
      ['data-kicad-renderer', 'schematic-ir-svg']
    ]),
    `  <title>${escapeText(title)}</title>`,
    renderBackground(viewport, normalized),
    renderPage(layout, normalized),
    renderLayer('symbols', renderSymbols(layout, viewport, normalized)),
    renderLayer('wires', [
      ...layout.wires.map((item) => renderPolyline('wire', item.id, item.points, item.item.stroke, viewport, normalized))
    ]),
    renderLayer('buses', [
      ...layout.buses.map((item) => renderPolyline('bus', item.id, item.points, item.item.stroke, viewport, normalized)),
      ...layout.busEntries.map((item) => renderBusEntry(
        item.id,
        item.at,
        'size' in item.item ? item.item.size : undefined,
        'stroke' in item.item ? item.item.stroke : undefined,
        viewport,
        normalized
      ))
    ]),
    renderLayer('junctions', layout.junctions.map((item) => renderJunction(item.id, item.at, 'diameter' in item.item ? item.item.diameter : undefined, viewport, normalized))),
    renderLayer('no-connects', layout.noConnects.map((item) => renderNoConnect(item.id, item.at, viewport, normalized))),
    renderLayer('labels', [
      ...layout.labels.map((item) => renderLabel('label', item.item, viewport, normalized)),
      ...layout.globalLabels.map((item) => renderLabel('global-label', item.item, viewport, normalized)),
      ...layout.hierarchicalLabels.map((item) => renderLabel('hierarchical-label', item.item, viewport, normalized))
    ]),
    renderLayer('sheets', layout.sheets.flatMap((item) => renderSheet(item.item, viewport, normalized))),
    '</svg>'
  ].filter((line) => line !== '').join('\n');
}
