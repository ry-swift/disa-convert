import { createSchematicLayout } from "./schematic-layout.js";
import { escapeAttribute, formatNumber, indentLines, svgElement } from "./svg-utils.js";
import { renderSvgStrokeText } from "./svg-newstroke-text.js";
import type { NormalizedSchematicOptions } from "./svg-schematic-renderer-types.js";
import { DEFAULT_WIRE_WIDTH_MM } from "./svg-schematic-renderer-style.js";

export function renderPage(layout: ReturnType<typeof createSchematicLayout>, options: NormalizedSchematicOptions): string {
  if (!layout.page) {
    return '';
  }
  return renderLayer('page', renderPageWorksheet(layout.page, options));
}

/**
 * 近似渲染 KiCad worksheet 外框、内框和分区标签。
 */
export function renderPageWorksheet(
  page: NonNullable<ReturnType<typeof createSchematicLayout>['page']>,
  options: NormalizedSchematicOptions
): string[] {
  const margin = 10;
  const left = margin;
  const top = margin;
  const right = normalizeWorksheetNumber(page.width - margin);
  const bottom = normalizeWorksheetNumber(page.height - margin);
  const color = options.theme.pageBorder;
  const innerLeft = left + 2;
  const innerRight = normalizeWorksheetNumber(right - 2);
  const innerTop = top + 2;
  const innerBottom = normalizeWorksheetNumber(bottom - 2);
  const zoneSize = 50;
  const columnCount = Math.max(1, Math.ceil((right - left) / zoneSize));
  const rowCount = Math.max(1, Math.ceil((bottom - top) / zoneSize));
  const items: string[] = [
    svgElement('rect', [['x', left], ['y', top], ['width', normalizeWorksheetNumber(right - left)], ['height', normalizeWorksheetNumber(bottom - top)], ['stroke', color], ['stroke-width', '0.18'], ['fill', 'none']]),
    svgElement('rect', [['x', innerLeft], ['y', innerTop], ['width', normalizeWorksheetNumber(innerRight - innerLeft)], ['height', normalizeWorksheetNumber(innerBottom - innerTop)], ['stroke', color], ['stroke-width', '0.18'], ['fill', 'none']])
  ];

  for (let index = 1; index < columnCount; index += 1) {
    const x = normalizeWorksheetNumber(left + zoneSize * index);
    items.push(svgElement('line', [['x1', x], ['y1', top], ['x2', x], ['y2', innerTop], ['stroke', color], ['stroke-width', '0.18']]));
    items.push(svgElement('line', [['x1', x], ['y1', innerBottom], ['x2', x], ['y2', bottom], ['stroke', color], ['stroke-width', '0.18']]));
  }
  for (let index = 1; index < rowCount; index += 1) {
    const y = normalizeWorksheetNumber(top + zoneSize * index);
    items.push(svgElement('line', [['x1', left], ['y1', y], ['x2', innerLeft], ['y2', y], ['stroke', color], ['stroke-width', '0.18']]));
    items.push(svgElement('line', [['x1', innerRight], ['y1', y], ['x2', right], ['y2', y], ['stroke', color], ['stroke-width', '0.18']]));
  }
  for (let index = 0; index < columnCount; index += 1) {
    const x = index === columnCount - 1 ? normalizeWorksheetNumber(right - 2) : normalizeWorksheetNumber(left + 25 + zoneSize * index);
    items.push(renderWorksheetText(String(index + 1), x, top + 1.65, color, 1.7333, 'start'));
    items.push(renderWorksheetText(String(index + 1), x, bottom - 0.35, color, 1.7333, 'start'));
  }
  for (let index = 0; index < rowCount; index += 1) {
    const y = normalizeWorksheetNumber(top + 25 + zoneSize * index + 0.65);
    const label = String.fromCharCode(65 + index);
    items.push(renderWorksheetText(label, left + 1, y, color, 1.7333));
    items.push(renderWorksheetText(label, right - 1, y, color, 1.7333));
  }
  return [...items, ...renderTitleBlock(page, options, color)];
}

/**
 * 渲染页面右下角标题栏和文件元信息。
 */
export function renderTitleBlock(
  page: NonNullable<ReturnType<typeof createSchematicLayout>['page']>,
  options: NormalizedSchematicOptions,
  color: string
): string[] {
  const right = normalizeWorksheetNumber(page.width - 12);
  const bottom = normalizeWorksheetNumber(page.height - 12);
  const left = normalizeWorksheetNumber(page.width - 120);
  const top = normalizeWorksheetNumber(bottom - 32);
  const sheetY = top + 17.75;
  const fileY = top + 20.45;
  const titleY = top + 24.3;
  const metaY = bottom - 4.15;
  const footerY = bottom - 1.35;
  return [
    svgElement('rect', [['x', left], ['y', top], ['width', normalizeWorksheetNumber(right - left)], ['height', normalizeWorksheetNumber(bottom - top)], ['stroke', color], ['stroke-width', '0.18'], ['fill', 'none']]),
    svgElement('line', [['x1', left], ['y1', top + 15.5], ['x2', right], ['y2', top + 15.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left], ['y1', top + 21.5], ['x2', right], ['y2', top + 21.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left], ['y1', top + 25.5], ['x2', right], ['y2', top + 25.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left], ['y1', top + 28.5], ['x2', right], ['y2', top + 28.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left + 20], ['y1', bottom - 6.5], ['x2', left + 20], ['y2', bottom - 3.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', right - 24], ['y1', bottom - 6.5], ['x2', right - 24], ['y2', bottom], ['stroke', color], ['stroke-width', '0.18']]),
    renderWorksheetText(`Sheet: ${options.sheetPath}`, left + 1, sheetY, color, 2, 'start'),
    renderWorksheetText(`File: ${options.fileName}`, left + 1, fileY, color, 2, 'start'),
    renderWorksheetText('Title: ', left + 1, titleY, color, 2.6666, 'start', '700'),
    renderWorksheetText(`Size: ${page.name}`, left + 1, metaY, color, 2, 'start'),
    renderWorksheetText('Date: ', left + 23, metaY, color, 2, 'start'),
    renderWorksheetText('Rev: ', right - 22, metaY, color, 2, 'start'),
    renderWorksheetText(`KiCad E.D.A. ${options.kicadVersion ?? ''}`.trim(), left + 1, footerY, color, 2, 'start'),
    renderWorksheetText('Id: 1/1', right - 22, footerY, color, 2, 'start')
  ];
}

export function normalizeWorksheetNumber(value: number): number {
  return Number(formatNumber(value));
}

/**
 * 使用 NewStroke 渲染 worksheet 文本。
 */
export function renderWorksheetText(
  value: string,
  x: number,
  y: number,
  color: string,
  size: number,
  anchor: 'middle' | 'start' = 'middle',
  weight?: string
): string {
  return renderSvgStrokeText({
    text: value,
    x,
    y,
    fontSize: size,
    color,
    lineWidth: weight ? 0.4 : DEFAULT_WIRE_WIDTH_MM,
    anchor: { x: anchor === 'start' ? 0 : 0.5, y: 0 },
    verticalAlign: 'baseline'
  });
}

/**
 * 用 `<g data-layer>` 包装一组 SVG 片段。
 */
export function renderLayer(name: string, body: readonly string[]): string {
  const filtered = body.filter(Boolean);
  return [
    `  <g data-layer="${escapeAttribute(name)}">`,
    indentLines(filtered, 4),
    '  </g>'
  ].join('\n');
}

/**
 * 渲染所有 symbol instance，并把库符号局部坐标投影到 schematic 页面坐标。
 */
