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
import { renderSymbolToSvgElements, type SvgSymbolElementRenderOptions } from './svg-symbol-renderer.js';

export interface SvgSchematicTheme {
  readonly background: string;
  readonly wire: string;
  readonly bus: string;
  readonly label: string;
  readonly sheetStroke: string;
  readonly sheetFill: string;
  readonly missingSymbol: string;
}

export interface SvgSchematicRenderOptions {
  readonly paddingMm?: number;
  readonly includeHiddenProperties?: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly theme?: Partial<SvgSchematicTheme>;
}

type SvgAttrValue = string | number | boolean | undefined;
type SvgAttr = readonly [name: string, value: SvgAttrValue];

const DEFAULT_THEME: SvgSchematicTheme = {
  background: 'none',
  wire: '#008484',
  bus: '#008484',
  label: '#006464',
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
    paddingMm: options.paddingMm ?? 2.54,
    includeHiddenProperties: options.includeHiddenProperties === true,
    ...(options.showPinNames !== undefined ? { showPinNames: options.showPinNames } : {}),
    ...(options.showPinNumbers !== undefined ? { showPinNumbers: options.showPinNumbers } : {}),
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
      transform: (point: KicadPoint) => schematicPointToSvgPoint(transformSchematicLocalPoint(point, at), viewport)
    };
    const body = item.symbol
      ? renderSymbolToSvgElements(item.symbol, symbolOptions).join('\n')
      : renderMissingSymbol(at, viewport, options);
    const properties = item.instance.properties.map((property) => renderProperty(property, viewport, options)).filter(Boolean).join('\n');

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
  const start = schematicPointToSvgPoint({ x: sheet.at.x, y: sheet.at.y + sheet.size.y }, viewport);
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

function renderProperty(property: PropertyIR, viewport: SchematicViewport, options: NormalizedSchematicOptions): string {
  if (!property.at || (property.hidden === true && !options.includeHiddenProperties)) {
    return '';
  }
  return renderText(property.value, property.at, property.effects, viewport, options, [
    ['data-kicad-kind', 'property'],
    ['data-kicad-id', property.id],
    ['data-property-key', property.key],
    ['fill', options.theme.label]
  ]);
}

function renderText(
  value: string,
  at: KicadAt,
  effects: TextEffects | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions,
  extraAttrs: readonly SvgAttr[]
): string {
  if (effects?.hidden === true && !options.includeHiddenProperties) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  const rotation = normalizeRotation(-at.rotation);
  return `${svgOpen('text', [
    ['x', formatNumber(point.x)],
    ['y', formatNumber(point.y)],
    ['font-family', 'ui-monospace, SFMono-Regular, Menlo, Consolas, monospace'],
    ['font-size', formatNumber(effects?.font?.size?.y ?? DEFAULT_TEXT_SIZE_MM)],
    ['font-weight', effects?.font?.bold ? '700' : undefined],
    ['font-style', effects?.font?.italic ? 'italic' : undefined],
    ['text-anchor', 'middle'],
    ['dominant-baseline', 'central'],
    ...extraAttrs,
    ['transform', rotation === 0 ? undefined : `rotate(${formatNumber(rotation)} ${formatNumber(point.x)} ${formatNumber(point.y)})`]
  ])}${escapeText(value)}</text>`;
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

function clamp(value: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, value));
}
