import type {
  FillStyle,
  KicadAt,
  KicadPoint,
  PropertyIR,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicLabelIR,
  SchematicSheetIR,
  SchematicSheetPinIR,
  StrokeStyle,
  TextEffects
} from '../../kicad/index.js';
import {
  createSchematicLayout,
  createSchematicViewport,
  schematicPointToSvgPoint,
  transformSchematicLocalPoint,
  type SchematicViewport
} from './schematic-layout.js';
import { kicadStrokeTextSizeMm } from './newstroke-text.js';
import { renderSvgStrokeText } from './svg-newstroke-text.js';
import { renderSymbolToSvgElements, type SvgSymbolElementRenderOptions } from './svg-symbol-renderer.js';

export interface SvgSchematicTheme {
  readonly background: string;
  readonly wire: string;
  readonly bus: string;
  readonly grid: string;
  readonly label: string;
  readonly pageBorder: string;
  readonly sheetStroke: string;
  readonly sheetFill: string;
  readonly missingSymbol: string;
}

export interface SvgSchematicRenderOptions {
  readonly paddingMm?: number;
  readonly includeHiddenProperties?: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly fileName?: string;
  readonly kicadVersion?: string;
  readonly sheetPath?: string;
  readonly theme?: Partial<SvgSchematicTheme>;
}

type SvgAttrValue = string | number | boolean | undefined;
type SvgAttr = readonly [name: string, value: SvgAttrValue];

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
const DEFAULT_WIRE_WIDTH_MM = 0.1524;
const DEFAULT_BUS_WIDTH_MM = 0.3048;
const DEFAULT_TEXT_SIZE_MM = 1.27;
const DEFAULT_MARKER_SIZE_MM = 1.27;
const DEFAULT_JUNCTION_DIAMETER_MM = 0.9144;

interface NormalizedSchematicOptions {
  readonly paddingMm: number;
  readonly includeHiddenProperties: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly fileName: string;
  readonly kicadVersion: string | undefined;
  readonly sheetPath: string;
  readonly theme: SvgSchematicTheme;
}

// Schematic IR -> SVG 字符串：
// SVG 是只读投影，所有业务身份来自 SchematicIR stable id，所有坐标变换来自 shared layout。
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

function normalizeOptions(options: SvgSchematicRenderOptions): NormalizedSchematicOptions {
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

function renderBackground(viewport: SchematicViewport, options: NormalizedSchematicOptions): string {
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

function renderPage(layout: ReturnType<typeof createSchematicLayout>, options: NormalizedSchematicOptions): string {
  if (!layout.page) {
    return '';
  }
  return renderLayer('page', [
    renderPageGrid(layout.page, options),
    ...renderPageWorksheet(layout.page, options)
  ]);
}

function renderPageGrid(
  page: NonNullable<ReturnType<typeof createSchematicLayout>['page']>,
  options: NormalizedSchematicOptions
): string {
  const step = 12.7;
  const dots: string[] = [];
  for (let x = step; x < page.width; x += step) {
    for (let y = step; y < page.height; y += step) {
      dots.push(svgElement('circle', [
        ['cx', formatNumber(x)],
        ['cy', formatNumber(y)],
        ['r', '0.12'],
        ['fill', options.theme.grid],
        ['fill-opacity', '0.55']
      ]));
    }
  }
  return `${svgOpen('g', [['data-kicad-kind', 'grid']])}\n${indentLines(dots, 2)}\n</g>`;
}

function renderPageWorksheet(
  page: NonNullable<ReturnType<typeof createSchematicLayout>['page']>,
  options: NormalizedSchematicOptions
): string[] {
  const margin = 10;
  const left = margin;
  const top = margin;
  const right = page.width - margin;
  const bottom = page.height - margin;
  const color = options.theme.pageBorder;
  const innerLeft = left + 2;
  const innerRight = right - 2;
  const innerTop = top + 2;
  const innerBottom = bottom - 2;
  const zoneSize = 50;
  const columnCount = Math.max(1, Math.ceil((right - left) / zoneSize));
  const rowCount = Math.max(1, Math.ceil((bottom - top) / zoneSize));
  const items: string[] = [
    svgElement('rect', [['x', left], ['y', top], ['width', right - left], ['height', bottom - top], ['stroke', color], ['stroke-width', '0.18'], ['fill', 'none']]),
    svgElement('rect', [['x', innerLeft], ['y', innerTop], ['width', innerRight - innerLeft], ['height', innerBottom - innerTop], ['stroke', color], ['stroke-width', '0.18'], ['fill', 'none']])
  ];

  for (let index = 1; index < columnCount; index += 1) {
    const x = left + zoneSize * index;
    items.push(svgElement('line', [['x1', x], ['y1', top], ['x2', x], ['y2', innerTop], ['stroke', color], ['stroke-width', '0.18']]));
    items.push(svgElement('line', [['x1', x], ['y1', innerBottom], ['x2', x], ['y2', bottom], ['stroke', color], ['stroke-width', '0.18']]));
  }
  for (let index = 1; index < rowCount; index += 1) {
    const y = top + zoneSize * index;
    items.push(svgElement('line', [['x1', left], ['y1', y], ['x2', innerLeft], ['y2', y], ['stroke', color], ['stroke-width', '0.18']]));
    items.push(svgElement('line', [['x1', innerRight], ['y1', y], ['x2', right], ['y2', y], ['stroke', color], ['stroke-width', '0.18']]));
  }
  for (let index = 0; index < columnCount; index += 1) {
    const x = index === columnCount - 1 ? right - 2 : left + 25 + zoneSize * index;
    items.push(renderWorksheetText(String(index + 1), x, top + 1.65, color, 1.7333, 'start'));
    items.push(renderWorksheetText(String(index + 1), x, bottom - 0.35, color, 1.7333, 'start'));
  }
  for (let index = 0; index < rowCount; index += 1) {
    const y = top + 25 + zoneSize * index + 0.65;
    const label = String.fromCharCode(65 + index);
    items.push(renderWorksheetText(label, left + 1, y, color, 1.7333));
    items.push(renderWorksheetText(label, right - 1, y, color, 1.7333));
  }
  return [...items, ...renderTitleBlock(page, options, color)];
}

function renderTitleBlock(
  page: NonNullable<ReturnType<typeof createSchematicLayout>['page']>,
  options: NormalizedSchematicOptions,
  color: string
): string[] {
  const right = page.width - 12;
  const bottom = page.height - 12;
  const left = page.width - 120;
  const top = bottom - 32;
  const sheetY = top + 17.75;
  const fileY = top + 20.45;
  const titleY = top + 24.3;
  const metaY = bottom - 4.15;
  const footerY = bottom - 1.35;
  return [
    svgElement('rect', [['x', left], ['y', top], ['width', right - left], ['height', bottom - top], ['stroke', color], ['stroke-width', '0.18'], ['fill', 'none']]),
    svgElement('line', [['x1', left], ['y1', top + 15.5], ['x2', right], ['y2', top + 15.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left], ['y1', top + 21.5], ['x2', right], ['y2', top + 21.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left], ['y1', top + 25.5], ['x2', right], ['y2', top + 25.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left], ['y1', top + 28.5], ['x2', right], ['y2', top + 28.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', left + 20], ['y1', bottom - 6.5], ['x2', left + 20], ['y2', bottom - 3.5], ['stroke', color], ['stroke-width', '0.18']]),
    svgElement('line', [['x1', right - 24], ['y1', bottom - 6.5], ['x2', right - 24], ['y2', bottom], ['stroke', color], ['stroke-width', '0.18']]),
    renderWorksheetText(`Sheet: ${options.sheetPath}`, left + 1, sheetY, color, 2, 'start'),
    renderWorksheetText(`File: ${options.fileName}`, left + 1, fileY, color, 2, 'start'),
    renderWorksheetText('Title:', left + 1, titleY, color, 2.6666, 'start', '700'),
    renderWorksheetText(`Size: ${page.name}`, left + 1, metaY, color, 2, 'start'),
    renderWorksheetText('Date:', left + 23, metaY, color, 2, 'start'),
    renderWorksheetText('Rev:', right - 22, metaY, color, 2, 'start'),
    renderWorksheetText(`KiCad E.D.A. ${options.kicadVersion ?? ''}`.trim(), left + 1, footerY, color, 2, 'start'),
    renderWorksheetText('Id: 1/1', right - 22, footerY, color, 2, 'start')
  ];
}

function renderWorksheetText(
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
    fontSize: size * 0.75,
    color,
    lineWidth: weight ? 0.4 : DEFAULT_WIRE_WIDTH_MM,
    anchor: { x: anchor === 'start' ? 0 : 0.5, y: 0 },
    verticalAlign: 'baseline'
  });
}

function renderLayer(name: string, body: readonly string[]): string {
  const filtered = body.filter(Boolean);
  return [
    `  <g data-layer="${escapeAttribute(name)}">`,
    indentLines(filtered, 4),
    '  </g>'
  ].join('\n');
}

function renderSymbols(
  layout: ReturnType<typeof createSchematicLayout>,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string[] {
  return layout.symbols.map((item) => {
    const at = item.instance.at;
    const symbolOptions: SvgSymbolElementRenderOptions = {
      includeHiddenProperties: options.includeHiddenProperties,
      ...(options.showPinNames !== undefined ? { showPinNames: options.showPinNames } : {}),
      ...(options.showPinNumbers !== undefined ? { showPinNumbers: options.showPinNumbers } : {}),
      includeProperties: false,
      units: item.units,
      transform: (point: KicadPoint) => schematicPointToSvgPoint(transformSchematicLocalPoint(point, at), viewport)
    };
    const body = item.symbol
      ? renderSymbolToSvgElements(item.symbol, symbolOptions).join('\n')
      : renderMissingSymbol(at, viewport, options);
    const instanceRotation = at?.rotation ?? 0;
    const properties = item.instance.properties
      .map((property) => renderProperty(property, viewport, options, instanceRotation))
      .filter(Boolean)
      .join('\n');

    return [
      svgOpen('g', [
        ['data-kicad-kind', 'symbol-instance'],
        ['data-kicad-id', item.id],
        ['data-lib-id', item.instance.libId]
      ]),
      indentLines([body, properties].filter(Boolean), 2),
      '</g>'
    ].join('\n');
  });
}

function renderMissingSymbol(at: KicadAt | undefined, viewport: SchematicViewport, options: NormalizedSchematicOptions): string {
  if (!at) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  const size = 2.54;
  return svgElement('rect', [
    ['data-kicad-kind', 'missing-symbol'],
    ['x', formatNumber(point.x - size / 2)],
    ['y', formatNumber(point.y - size / 2)],
    ['width', formatNumber(size)],
    ['height', formatNumber(size)],
    ['stroke', options.theme.missingSymbol],
    ['stroke-width', formatNumber(DEFAULT_WIRE_WIDTH_MM)],
    ['fill', 'none']
  ]);
}

function renderPolyline(
  kind: 'wire' | 'bus',
  id: string,
  points: readonly KicadPoint[],
  stroke: StrokeStyle | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (points.length < 2) {
    return '';
  }
  return svgElement('polyline', [
    ['data-kicad-kind', kind],
    ['data-kicad-id', id],
    ['points', points.map((point) => formatPoint(schematicPointToSvgPoint(point, viewport))).join(' ')],
    ['stroke', colorFromKiCad(stroke?.color, kind === 'bus' ? options.theme.bus : options.theme.wire).color],
    ['stroke-width', formatNumber(strokeWidthMm(stroke?.width, kind === 'bus' ? DEFAULT_BUS_WIDTH_MM : DEFAULT_WIRE_WIDTH_MM))],
    ['fill', 'none'],
    ['stroke-linecap', 'round'],
    ['stroke-linejoin', 'round']
  ]);
}

function renderBusEntry(
  id: string,
  at: KicadAt | undefined,
  size: KicadPoint | undefined,
  stroke: StrokeStyle | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!at || !size) {
    return '';
  }
  return renderPolyline('bus', id, [at, { x: at.x + size.x, y: at.y + size.y }], stroke, viewport, options);
}

function renderJunction(
  id: string,
  at: KicadAt | undefined,
  diameter: number | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!at) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  return svgElement('circle', [
    ['data-kicad-kind', 'junction'],
    ['data-kicad-id', id],
    ['cx', formatNumber(point.x)],
    ['cy', formatNumber(point.y)],
    ['r', formatNumber(Math.max((diameter ?? DEFAULT_JUNCTION_DIAMETER_MM) / 2, DEFAULT_JUNCTION_DIAMETER_MM / 2))],
    ['fill', options.theme.wire]
  ]);
}

function renderNoConnect(
  id: string,
  at: KicadAt | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!at) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  const size = DEFAULT_MARKER_SIZE_MM / 2;
  return svgElement('path', [
    ['data-kicad-kind', 'no-connect'],
    ['data-kicad-id', id],
    ['d', [
      `M ${formatNumber(point.x - size)} ${formatNumber(point.y - size)}`,
      `L ${formatNumber(point.x + size)} ${formatNumber(point.y + size)}`,
      `M ${formatNumber(point.x + size)} ${formatNumber(point.y - size)}`,
      `L ${formatNumber(point.x - size)} ${formatNumber(point.y + size)}`
    ].join(' ')],
    ['stroke', options.theme.wire],
    ['stroke-width', formatNumber(DEFAULT_WIRE_WIDTH_MM)],
    ['fill', 'none']
  ]);
}

function renderLabel(
  kind: 'label' | 'global-label' | 'hierarchical-label',
  label: SchematicLabelIR | SchematicGlobalLabelIR | SchematicHierarchicalLabelIR,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!label.at) {
    return '';
  }
  return renderText(label.text, label.at, label.effects, viewport, options, [
    ['data-kicad-kind', kind],
    ['data-kicad-id', label.id],
    ['fill', options.theme.label]
  ]);
}

function renderSheet(sheet: SchematicSheetIR, viewport: SchematicViewport, options: NormalizedSchematicOptions): string[] {
  if (!sheet.at || !sheet.size) {
    return [];
  }
  const start = schematicPointToSvgPoint(sheet.at, viewport);
  const body = svgElement('rect', [
    ['data-kicad-kind', 'sheet'],
    ['data-kicad-id', sheet.id],
    ['x', formatNumber(start.x)],
    ['y', formatNumber(start.y)],
    ['width', formatNumber(Math.max(sheet.size.x, 0))],
    ['height', formatNumber(Math.max(sheet.size.y, 0))],
    ...strokeAttrs(sheet.stroke, options.theme.sheetStroke),
    ...fillAttrs(sheet.fill, options.theme.sheetFill)
  ]);
  return [
    body,
    ...sheet.properties.map((property) => renderProperty(property, viewport, options)).filter(Boolean),
    ...sheet.pins.flatMap((pin) => renderSheetPin(pin, viewport, options))
  ];
}

function renderSheetPin(pin: SchematicSheetPinIR, viewport: SchematicViewport, options: NormalizedSchematicOptions): string[] {
  if (!pin.at) {
    return [];
  }
  const point = schematicPointToSvgPoint(pin.at, viewport);
  const text = renderText(pin.name, pin.at, pin.effects, viewport, options, [
    ['data-kicad-kind', 'sheet-pin'],
    ['data-kicad-id', pin.id],
    ['data-pin-type', pin.electricalType],
    ['fill', options.theme.label]
  ]);
  return [
    svgElement('line', [
      ['data-kicad-kind', 'sheet-pin-line'],
      ['data-kicad-id', pin.id],
      ['x1', formatNumber(point.x - 1.27)],
      ['y1', formatNumber(point.y)],
      ['x2', formatNumber(point.x + 1.27)],
      ['y2', formatNumber(point.y)],
      ['stroke', options.theme.sheetStroke],
      ['stroke-width', formatNumber(DEFAULT_WIRE_WIDTH_MM)]
    ]),
    text
  ].filter(Boolean);
}

function renderProperty(
  property: PropertyIR,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions,
  rotationOffset = 0
): string {
  if (!property.at || (property.hidden === true && !options.includeHiddenProperties)) {
    return '';
  }
  return renderText(property.value, property.at, property.effects, viewport, options, [
    ['data-kicad-kind', 'property'],
    ['data-kicad-id', property.id],
    ['data-property-key', property.key],
    ['fill', options.theme.label]
  ], rotationOffset);
}

function renderText(
  value: string,
  at: KicadAt,
  effects: TextEffects | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions,
  extraAttrs: readonly SvgAttr[],
  rotationOffset = 0
): string {
  if (effects?.hidden === true && !options.includeHiddenProperties) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  const rawRotation = at.rotation + rotationOffset;
  const rotation = normalizeReadableTextRotation(-rawRotation);
  return renderSvgStrokeText({
    text: value,
    x: point.x,
    y: point.y,
    fontSize: kicadTextFontSizeMm(effects?.font?.size?.y),
    color: textColor(extraAttrs, options.theme.label),
    lineWidth: DEFAULT_WIRE_WIDTH_MM,
    anchor: { x: schematicTextAnchorX(effects?.justify, rawRotation), y: 0.5 },
    rotation,
    extraAttrs
  });
}

function kicadTextFontSizeMm(sizeMm: number | undefined): number {
  return kicadStrokeTextSizeMm(sizeMm, DEFAULT_TEXT_SIZE_MM);
}

function textColor(attrs: readonly SvgAttr[], fallback: string): string {
  const fill = attrs.find(([name]) => name === 'fill')?.[1];
  return typeof fill === 'string' ? fill : fallback;
}

function strokeAttrs(stroke: StrokeStyle | undefined, fallback: string): SvgAttr[] {
  if (stroke?.type === 'none') {
    return [['stroke', 'none']];
  }
  const color = colorFromKiCad(stroke?.color, fallback);
  return [
    ['stroke', color.color],
    ['stroke-width', formatNumber(strokeWidthMm(stroke?.width, DEFAULT_WIRE_WIDTH_MM))],
    ['stroke-opacity', color.alpha === 1 ? undefined : formatNumber(color.alpha)]
  ];
}

function fillAttrs(fill: FillStyle | undefined, fallback: string): SvgAttr[] {
  if ((fill?.type ?? 'background') === 'none') {
    return [['fill', 'none']];
  }
  const color = colorFromKiCad(fill?.color, fallback);
  return [
    ['fill', color.color],
    ['fill-opacity', color.alpha === 1 ? undefined : formatNumber(color.alpha)]
  ];
}

function strokeWidthMm(width: number | undefined, fallback: number): number {
  if (width === undefined || width === 0) {
    return fallback;
  }
  return Math.max(0, width);
}

function colorFromKiCad(color: readonly number[] | undefined, fallback: string): { readonly color: string; readonly alpha: number } {
  if (!color || color.length < 3) {
    return { color: fallback, alpha: 1 };
  }
  const [red = 0, green = 0, blue = 0] = color;
  const alpha = color[3] === undefined ? 1 : color[3] > 1 ? clamp(color[3] / 255, 0, 1) : clamp(color[3], 0, 1);
  return {
    color: `#${[red, green, blue].map((value) => clamp(Math.round(value), 0, 255).toString(16).padStart(2, '0')).join('')}`,
    alpha
  };
}

function svgOpen(name: string, attrs: readonly SvgAttr[]): string {
  return `<${name}${renderAttrs(attrs)}>`;
}

function svgElement(name: string, attrs: readonly SvgAttr[]): string {
  return `<${name}${renderAttrs(attrs)}/>`;
}

function renderAttrs(attrs: readonly SvgAttr[]): string {
  const rendered = attrs
    .filter(([, value]) => value !== undefined && value !== false)
    .map(([name, value]) => `${name}="${escapeAttribute(String(value))}"`);
  return rendered.length > 0 ? ` ${rendered.join(' ')}` : '';
}

function indentLines(lines: readonly string[], spaces: number): string {
  const padding = ' '.repeat(spaces);
  return lines
    .filter((line) => line !== '')
    .flatMap((line) => line.split('\n'))
    .map((line) => `${padding}${line}`)
    .join('\n');
}

function formatPoint(point: KicadPoint): string {
  return `${formatNumber(point.x)},${formatNumber(point.y)}`;
}

function formatNumber(value: number): string {
  const normalized = Object.is(value, -0) ? 0 : Math.round(value * 10000) / 10000;
  if (Number.isInteger(normalized)) {
    return String(normalized);
  }
  return normalized.toFixed(4).replace(/0+$/u, '').replace(/\.$/u, '');
}

function escapeText(value: string): string {
  return value
    .replace(/&/gu, '&amp;')
    .replace(/</gu, '&lt;')
    .replace(/>/gu, '&gt;');
}

function escapeAttribute(value: string): string {
  return escapeText(value)
    .replace(/"/gu, '&quot;')
    .replace(/'/gu, '&apos;');
}

function normalizeRotation(rotation: number): number {
  const normalized = ((rotation % 360) + 360) % 360;
  return normalized > 180 ? normalized - 360 : normalized;
}

function normalizeReadableTextRotation(rotation: number): number {
  const normalized = normalizeRotation(rotation);
  return Math.abs(normalized) === 180 ? 0 : normalized;
}

function schematicTextAnchor(justify: readonly string[] | undefined, rawRotation: number): string {
  const mirrored = Math.abs(normalizeRotation(rawRotation)) === 180;
  if (justify?.includes('left')) {
    return mirrored ? 'end' : 'start';
  }
  if (justify?.includes('right')) {
    return mirrored ? 'start' : 'end';
  }
  return 'middle';
}

function schematicTextAnchorX(justify: readonly string[] | undefined, rawRotation: number): number {
  const anchor = schematicTextAnchor(justify, rawRotation);
  if (anchor === 'start') {
    return 0;
  }
  if (anchor === 'end') {
    return 1;
  }
  return 0.5;
}

function clamp(value: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, value));
}
