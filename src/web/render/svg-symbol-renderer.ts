import type {
  FillStyle,
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint,
  PinIR,
  PropertyIR,
  StrokeStyle,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR,
  TextEffects
} from '../../kicad/index.js';
import { renderSvgStrokeText } from './svg-newstroke-text.js';
import { createSymbolLayout, pinEndPoint, pinNumberPlacement, rectangleCorners } from './symbol-layout.js';

export interface SvgSymbolTheme {
  readonly symbolStroke: string;
  readonly bodyFill: string;
  readonly propertyText: string;
  readonly pinText: string;
  readonly hidden: string;
  readonly background: string;
}

export interface SvgSymbolRenderOptions {
  readonly paddingMm?: number;
  readonly includeHiddenPins?: boolean;
  readonly includeHiddenProperties?: boolean;
  readonly includeHiddenText?: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly theme?: Partial<SvgSymbolTheme>;
}

interface NormalizedSvgOptions {
  readonly paddingMm: number;
  readonly includeHiddenPins: boolean;
  readonly includeHiddenProperties: boolean;
  readonly includeHiddenText: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly theme: SvgSymbolTheme;
}

interface SvgPoint {
  readonly x: number;
  readonly y: number;
}

export type SvgPointTransform = (point: KicadPoint) => SvgPoint;

export interface SvgSymbolElementRenderOptions extends SvgSymbolRenderOptions {
  readonly idPrefix?: string;
  readonly transform?: SvgPointTransform;
  readonly includeProperties?: boolean;
  readonly units?: readonly SymbolUnitIR[];
}

interface SvgViewport {
  readonly minX: number;
  readonly minY: number;
  readonly width: number;
  readonly height: number;
  readonly transform: (point: KicadPoint) => SvgPoint;
}

type SvgAttrValue = string | number | boolean | undefined;
type SvgAttr = readonly [name: string, value: SvgAttrValue];

const DEFAULT_THEME: SvgSymbolTheme = {
  symbolStroke: '#840000',
  bodyFill: '#ffffc2',
  propertyText: '#006464',
  pinText: '#a90000',
  hidden: '#b8b8b8',
  background: 'none'
};
const DEFAULT_PADDING_MM = 2.54;
const DEFAULT_STROKE_WIDTH_MM = 0.1524;
const DEFAULT_TEXT_SIZE_MM = 1.27;
const DEFAULT_PIN_NAME_OFFSET_MM = 0.508;
const KICAD_TEXT_FONT_SCALE = 1;
const TWO_PI = Math.PI * 2;

// Symbol IR -> SVG 字符串：
// SVG 只是只读投影，所有 KiCad 业务语义仍然来自 SymbolLibraryIR。
// 坐标在这里统一从 KiCad mm 世界坐标转换到 SVG viewBox 坐标，保证输出可快照测试。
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

function normalizeOptions(options: SvgSymbolRenderOptions): NormalizedSvgOptions {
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

function createViewport(bounds: { minX: number; minY: number; maxX: number; maxY: number }, paddingMm: number): SvgViewport {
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

function renderBackground(viewport: SvgViewport, options: NormalizedSvgOptions): string {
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

function renderGraphic(
  graphic: KicadGraphicItemAst,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  switch (graphic.kind) {
    case 'rectangle':
      return renderRectangle(graphic, viewport, options);
    case 'polyline':
      return renderPolyline(graphic, viewport, options);
    case 'circle':
      return renderCircle(graphic, viewport, options);
    case 'arc':
      return renderArc(graphic, viewport, options);
    case 'bezier':
      return renderBezier(graphic, viewport, options);
    case 'text':
      return renderGraphicText(graphic, viewport, options);
  }
}

function renderRectangle(
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'rectangle' }>,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  const rect = rectangleCorners(graphic);
  if (!rect) {
    return '';
  }

  const corners = [
    viewport.transform({ x: rect.x, y: rect.y }),
    viewport.transform({ x: rect.x + rect.width, y: rect.y }),
    viewport.transform({ x: rect.x + rect.width, y: rect.y + rect.height }),
    viewport.transform({ x: rect.x, y: rect.y + rect.height })
  ];
  if (rect.width === 0 || rect.height === 0) {
    const [start, , end] = corners;
    if (!start || !end) {
      return '';
    }
    return svgElement('path', [
      ['data-kicad-kind', 'rectangle'],
      ['d', `M ${formatPoint(start)} L ${formatPoint(end)}`],
      ...strokeAttrs(graphic.stroke, options),
      ['fill', 'none']
    ]);
  }

  return svgElement('polygon', [
    ['data-kicad-kind', 'rectangle'],
    ['points', corners.map(formatPoint).join(' ')],
    ...graphicStyleAttrs(graphic.stroke, graphic.fill, options)
  ]);
}

function renderPolyline(
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'polyline' }>,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  if (graphic.points.length < 2) {
    return '';
  }

  const points = graphic.points.map(viewport.transform);
  const hasFill = fillType(graphic.fill) !== 'none' && points.length >= 3;
  return svgElement(hasFill ? 'polygon' : 'polyline', [
    ['data-kicad-kind', 'polyline'],
    ['points', points.map(formatPoint).join(' ')],
    ...graphicStyleAttrs(graphic.stroke, hasFill ? graphic.fill : { type: 'none', unknownEntries: [] }, options)
  ]);
}

function renderCircle(
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'circle' }>,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  if (!graphic.center || graphic.radius === undefined) {
    return '';
  }

  const center = viewport.transform(graphic.center);
  return svgElement('circle', [
    ['data-kicad-kind', 'circle'],
    ['cx', formatNumber(center.x)],
    ['cy', formatNumber(center.y)],
    ['r', formatNumber(Math.max(graphic.radius, 0))],
    ...graphicStyleAttrs(graphic.stroke, graphic.fill, options)
  ]);
}

function renderArc(
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'arc' }>,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  if (!graphic.start || !graphic.mid || !graphic.end) {
    return '';
  }

  const start = viewport.transform(graphic.start);
  const mid = viewport.transform(graphic.mid);
  const end = viewport.transform(graphic.end);
  const circle = circleFromThreePoints(start, mid, end);
  const d = circle
    ? arcPathData(start, mid, end, circle)
    : `M ${formatPoint(start)} L ${formatPoint(mid)} L ${formatPoint(end)}`;

  return svgElement('path', [
    ['data-kicad-kind', 'arc'],
    ['d', d],
    ...strokeAttrs(graphic.stroke, options),
    ['fill', 'none']
  ]);
}

function renderBezier(
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'bezier' }>,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  if (graphic.points.length < 2) {
    return '';
  }

  const points = graphic.points.map(viewport.transform);
  const commands = [`M ${formatPoint(points[0]!)}`];
  let index = 1;
  for (; index + 2 < points.length; index += 3) {
    commands.push(`C ${formatPoint(points[index]!)} ${formatPoint(points[index + 1]!)} ${formatPoint(points[index + 2]!)}`);
  }
  for (; index < points.length; index += 1) {
    commands.push(`L ${formatPoint(points[index]!)}`);
  }

  const hasFill = fillType(graphic.fill) !== 'none' && points.length >= 4;
  if (hasFill) {
    commands.push('Z');
  }

  return svgElement('path', [
    ['data-kicad-kind', 'bezier'],
    ['d', commands.join(' ')],
    ...graphicStyleAttrs(graphic.stroke, hasFill ? graphic.fill : { type: 'none', unknownEntries: [] }, options)
  ]);
}

function renderGraphicText(
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'text' }>,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  if (!graphic.at) {
    return '';
  }

  return renderText(graphic.value, graphic.at, graphic.effects, viewport, options, [
    ['data-kicad-kind', 'text'],
    ['fill', options.theme.propertyText]
  ]);
}

function renderProperty(
  property: PropertyIR,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string {
  if (!property.at || (property.hidden === true && !options.includeHiddenProperties)) {
    return '';
  }

  const color = property.hidden === true ? options.theme.hidden : options.theme.propertyText;
  return renderText(property.value, property.at, property.effects, viewport, options, [
    ['data-kicad-kind', 'property'],
    ['data-property-key', property.key],
    ['fill', color]
  ]);
}

function renderPin(
  pin: PinIR,
  symbol: SymbolIR,
  viewport: SvgViewport,
  options: NormalizedSvgOptions
): string[] {
  if (!pin.at || pin.length === undefined || (pin.hidden === true && !options.includeHiddenPins)) {
    return [];
  }

  const start = viewport.transform(pin.at);
  const end = viewport.transform(pinEndPoint(pin.at, pin.length));
  const color = pin.hidden === true ? options.theme.hidden : options.theme.symbolStroke;
  const showPinNumber = shouldShowPinNumbers(symbol, options);
  const showPinName = shouldShowPinNames(symbol, options);
  const pinAttrs: SvgAttr[] = [
    ['data-kicad-kind', 'pin'],
    ['data-pin-type', pin.electricalType],
    ['data-pin-style', pin.graphicStyle],
    ['data-pin-number', showPinNumber ? pin.number : undefined],
    ['d', `M ${formatPoint(start)} L ${formatPoint(end)}`],
    ...strokeAttrs(undefined, options, color),
    ['fill', 'none']
  ];
  const elements = [svgElement('path', pinAttrs)];

  elements.push(...renderPinStyleMarkers(pin, start, end, color, options));

  if (pin.electricalType === 'no_connect') {
    elements.push(renderNoConnectMarker(start, color, options));
  }

  if (showPinNumber && pin.number && !isHiddenText(pin.numberEffects, options)) {
    elements.push(renderPinNumber(pin, start, end, options));
  }

  if (showPinName && pin.name && !isHiddenText(pin.nameEffects, options)) {
    elements.push(renderPinName(pin, symbol, start, end, options));
  }

  return elements.filter(Boolean);
}

function renderPinStyleMarkers(
  pin: PinIR,
  start: SvgPoint,
  end: SvgPoint,
  color: string,
  options: NormalizedSvgOptions
): string[] {
  const elements: string[] = [];
  const radius = 0.635;
  if (pin.graphicStyle.includes('inverted')) {
    elements.push(svgElement('circle', [
      ['data-kicad-kind', 'pin-style-marker'],
      ['data-pin-style', pin.graphicStyle],
      ['cx', formatNumber(end.x)],
      ['cy', formatNumber(end.y)],
      ['r', formatNumber(radius)],
      ['fill', options.theme.bodyFill],
      ...strokeAttrs(undefined, options, color)
    ]));
  }

  if (pin.graphicStyle.includes('clock')) {
    elements.push(renderClockMarker(start, end, color, options, pin.graphicStyle));
  }

  if (pin.graphicStyle === 'non_logic') {
    elements.push(renderNoConnectMarker(end, color, options, 'pin-style-marker'));
  }

  return elements;
}

function renderClockMarker(
  start: SvgPoint,
  end: SvgPoint,
  color: string,
  options: NormalizedSvgOptions,
  style: string
): string {
  const vector = normalizeVector({ x: end.x - start.x, y: end.y - start.y });
  const normal = { x: -vector.y, y: vector.x };
  const size = 1.016;
  const base = {
    x: end.x - vector.x * size,
    y: end.y - vector.y * size
  };
  const p1 = {
    x: base.x + normal.x * size * 0.55,
    y: base.y + normal.y * size * 0.55
  };
  const p2 = {
    x: base.x - normal.x * size * 0.55,
    y: base.y - normal.y * size * 0.55
  };

  return svgElement('path', [
    ['data-kicad-kind', 'pin-style-marker'],
    ['data-pin-style', style],
    ['d', `M ${formatPoint(p1)} L ${formatPoint(end)} L ${formatPoint(p2)}`],
    ...strokeAttrs(undefined, options, color),
    ['fill', 'none']
  ]);
}

function renderNoConnectMarker(
  point: SvgPoint,
  color: string,
  options: NormalizedSvgOptions,
  kind = 'no-connect'
): string {
  const size = 0.762;
  return svgElement('path', [
    ['data-kicad-kind', kind],
    ['d', [
      `M ${formatNumber(point.x - size)} ${formatNumber(point.y - size)}`,
      `L ${formatNumber(point.x + size)} ${formatNumber(point.y + size)}`,
      `M ${formatNumber(point.x + size)} ${formatNumber(point.y - size)}`,
      `L ${formatNumber(point.x - size)} ${formatNumber(point.y + size)}`
    ].join(' ')],
    ...strokeAttrs(undefined, options, color),
    ['fill', 'none']
  ]);
}

function renderPinNumber(
  pin: PinIR,
  start: SvgPoint,
  end: SvgPoint,
  options: NormalizedSvgOptions
): string {
  const placement = pinNumberPlacement(start, end, 1, pin.numberEffects?.font?.size?.y);

  return renderTextAtSvgPoint(pin.number ?? '', { x: placement.x, y: placement.y }, 0, pin.numberEffects, options, [
    ['data-kicad-kind', 'pin-number'],
    ['data-pin-number', pin.number],
    ['fill', pin.hidden === true ? options.theme.hidden : options.theme.pinText],
    ['dominant-baseline', dominantBaselineFromAnchorY(placement.anchor.y)],
    ['text-anchor', textAnchorFromAnchorX(placement.anchor.x)]
  ]);
}

function renderPinName(
  pin: PinIR,
  symbol: SymbolIR,
  start: SvgPoint,
  end: SvgPoint,
  options: NormalizedSvgOptions
): string {
  const offset = symbol.pinNames?.offset ?? DEFAULT_PIN_NAME_OFFSET_MM;
  const vector = normalizeVector({ x: end.x - start.x, y: end.y - start.y });
  const position = {
    x: end.x + vector.x * offset,
    y: end.y + vector.y * offset
  };
  const horizontalPin = Math.abs(vector.x) >= Math.abs(vector.y);
  const anchor = horizontalPin ? (vector.x >= 0 ? 'start' : 'end') : 'middle';

  return renderTextAtSvgPoint(pin.name ?? '', position, 0, pin.nameEffects, options, [
    ['data-kicad-kind', 'pin-name'],
    ['data-pin-name', pin.name],
    ['fill', pin.hidden === true ? options.theme.hidden : options.theme.pinText],
    ['text-anchor', anchor]
  ]);
}

function renderText(
  value: string,
  at: KicadAt,
  effects: TextEffects | undefined,
  viewport: SvgViewport,
  options: NormalizedSvgOptions,
  extraAttrs: readonly SvgAttr[]
): string {
  if (isHiddenText(effects, options)) {
    return '';
  }

  const point = viewport.transform(at);
  return renderTextAtSvgPoint(value, point, at.rotation, effects, options, extraAttrs);
}

function renderTextAtSvgPoint(
  value: string,
  point: SvgPoint,
  kicadRotation: number,
  effects: TextEffects | undefined,
  options: NormalizedSvgOptions,
  extraAttrs: readonly SvgAttr[]
): string {
  if (isHiddenText(effects, options)) {
    return '';
  }

  const rotation = normalizeRotation(-kicadRotation);
  const mergedAttrs = mergeTextAttrs([
    ['dominant-baseline', dominantBaseline(effects?.justify)],
    ['text-anchor', textAnchor(effects?.justify)],
    ...extraAttrs
  ]);
  const color = textColor(mergedAttrs, options.theme.propertyText);

  return renderSvgStrokeText({
    text: value,
    x: point.x,
    y: point.y,
    fontSize: kicadTextFontSizeMm(effects?.font?.size?.y),
    color,
    lineWidth: effects?.font?.bold ? 0.3 : DEFAULT_STROKE_WIDTH_MM,
    anchor: {
      x: anchorXFromTextAnchor(attrString(mergedAttrs, 'text-anchor')),
      y: anchorYFromDominantBaseline(attrString(mergedAttrs, 'dominant-baseline'))
    },
    rotation,
    extraAttrs: semanticTextAttrs(mergedAttrs)
  });
}

function mergeTextAttrs(attrs: readonly SvgAttr[]): SvgAttr[] {
  const entries = new Map<string, SvgAttrValue>();
  for (const [name, value] of attrs) {
    entries.set(name, value);
  }
  return Array.from(entries.entries());
}

function kicadTextFontSizeMm(sizeMm: number | undefined): number {
  return (sizeMm ?? DEFAULT_TEXT_SIZE_MM) * KICAD_TEXT_FONT_SCALE;
}

function textColor(attrs: readonly SvgAttr[], fallback: string): string {
  const fill = attrs.find(([name]) => name === 'fill')?.[1];
  return typeof fill === 'string' ? fill : fallback;
}

function attrString(attrs: readonly SvgAttr[], name: string): string | undefined {
  const value = attrs.find(([attrName]) => attrName === name)?.[1];
  return typeof value === 'string' ? value : undefined;
}

function semanticTextAttrs(attrs: readonly SvgAttr[]): SvgAttr[] {
  const rendererOwnedAttrs = new Set([
    'dominant-baseline',
    'font-family',
    'font-size',
    'font-style',
    'font-weight',
    'text-anchor',
    'transform',
    'x',
    'y'
  ]);
  return attrs.filter(([name]) => !rendererOwnedAttrs.has(name));
}

function shouldShowPinNames(symbol: SymbolIR, options: NormalizedSvgOptions): boolean {
  return options.showPinNames ?? symbol.pinNames?.hidden !== true;
}

function shouldShowPinNumbers(symbol: SymbolIR, options: NormalizedSvgOptions): boolean {
  return options.showPinNumbers ?? symbol.pinNumbers?.hidden !== true;
}

function isHiddenText(effects: TextEffects | undefined, options: NormalizedSvgOptions): boolean {
  return effects?.hidden === true && !options.includeHiddenText;
}

function graphicStyleAttrs(
  stroke: StrokeStyle | undefined,
  fill: FillStyle | undefined,
  options: NormalizedSvgOptions
): SvgAttr[] {
  return [
    ...strokeAttrs(stroke, options),
    ...fillAttrs(stroke, fill, options)
  ];
}

function strokeAttrs(
  stroke: StrokeStyle | undefined,
  options: NormalizedSvgOptions,
  forcedColor?: string
): SvgAttr[] {
  const color = forcedColor ?? colorFromKiCad(stroke?.color, options.theme.symbolStroke).color;
  const alpha = forcedColor ? 1 : colorFromKiCad(stroke?.color, options.theme.symbolStroke).alpha;
  const type = stroke?.type ?? 'default';
  if (type === 'none') {
    return [['stroke', 'none']];
  }

  return [
    ['stroke', color],
    ['stroke-width', formatNumber(strokeWidthMm(stroke?.width))],
    ['stroke-opacity', alpha === 1 ? undefined : formatNumber(alpha)],
    ['stroke-linecap', 'round'],
    ['stroke-linejoin', 'round'],
    ['stroke-dasharray', strokeDashArray(type)]
  ];
}

function fillAttrs(
  stroke: StrokeStyle | undefined,
  fill: FillStyle | undefined,
  options: NormalizedSvgOptions
): SvgAttr[] {
  const type = fillType(fill);
  if (type === 'none') {
    return [['fill', 'none']];
  }

  if (type === 'outline') {
    const strokeColor = colorFromKiCad(stroke?.color, options.theme.symbolStroke);
    return [
      ['fill', strokeColor.color],
      ['fill-opacity', strokeColor.alpha === 1 ? undefined : formatNumber(strokeColor.alpha)]
    ];
  }

  const fillColor = colorFromKiCad(fill?.color, options.theme.bodyFill);
  return [
    ['fill', fillColor.color],
    ['fill-opacity', fillColor.alpha === 1 ? undefined : formatNumber(fillColor.alpha)]
  ];
}

function fillType(fill: FillStyle | undefined): string {
  return fill?.type ?? 'none';
}

function strokeWidthMm(width: number | undefined): number {
  if (width === undefined || width === 0) {
    return DEFAULT_STROKE_WIDTH_MM;
  }
  return Math.max(0, width);
}

function strokeDashArray(type: string): string | undefined {
  switch (type) {
    case 'dash':
      return `${formatNumber(1.2)} ${formatNumber(0.6)}`;
    case 'dot':
      return `${formatNumber(0.2)} ${formatNumber(0.45)}`;
    case 'dash_dot':
      return `${formatNumber(1.2)} ${formatNumber(0.45)} ${formatNumber(0.2)} ${formatNumber(0.45)}`;
    case 'dash_dot_dot':
      return `${formatNumber(1.2)} ${formatNumber(0.45)} ${formatNumber(0.2)} ${formatNumber(0.45)} ${formatNumber(0.2)} ${formatNumber(0.45)}`;
    default:
      return undefined;
  }
}

function colorFromKiCad(color: readonly number[] | undefined, fallback: string): { readonly color: string; readonly alpha: number } {
  if (!color || color.length < 3) {
    return { color: fallback, alpha: 1 };
  }

  const alpha = alphaFromKiCad(color);
  if (alpha === 0) {
    return { color: fallback, alpha: 1 };
  }

  const [red = 0, green = 0, blue = 0] = color;
  return {
    color: rgbToHex(red, green, blue),
    alpha
  };
}

function alphaFromKiCad(color: readonly number[]): number {
  const alpha = color[3];
  if (alpha === undefined) {
    return 1;
  }
  if (alpha > 1) {
    return clamp(alpha / 255, 0, 1);
  }
  return clamp(alpha, 0, 1);
}

function rgbToHex(red: number, green: number, blue: number): string {
  return `#${[red, green, blue].map((value) => clamp(Math.round(value), 0, 255).toString(16).padStart(2, '0')).join('')}`;
}

function textAnchor(justify: readonly string[] | undefined): string {
  if (justify?.includes('left')) {
    return 'start';
  }
  if (justify?.includes('right')) {
    return 'end';
  }
  return 'middle';
}

function textAnchorFromAnchorX(anchorX: number): string {
  if (anchorX <= 0) {
    return 'start';
  }
  if (anchorX >= 1) {
    return 'end';
  }
  return 'middle';
}

function anchorXFromTextAnchor(anchor: string | undefined): number {
  if (anchor === 'start') {
    return 0;
  }
  if (anchor === 'end') {
    return 1;
  }
  return 0.5;
}

function dominantBaseline(justify: readonly string[] | undefined): string {
  if (justify?.includes('top')) {
    return 'hanging';
  }
  if (justify?.includes('bottom')) {
    return 'text-after-edge';
  }
  return 'central';
}

function anchorYFromDominantBaseline(baseline: string | undefined): number {
  if (baseline === 'hanging') {
    return 0;
  }
  if (baseline === 'text-after-edge') {
    return 1;
  }
  return 0.5;
}

function dominantBaselineFromAnchorY(anchorY: number): string {
  if (anchorY <= 0) {
    return 'hanging';
  }
  if (anchorY >= 1) {
    return 'text-after-edge';
  }
  return 'central';
}

function normalizeVector(vector: SvgPoint): SvgPoint {
  const length = Math.hypot(vector.x, vector.y);
  if (length === 0) {
    return { x: 1, y: 0 };
  }
  return {
    x: vector.x / length,
    y: vector.y / length
  };
}

function circleFromThreePoints(
  first: SvgPoint,
  second: SvgPoint,
  third: SvgPoint
): { readonly x: number; readonly y: number; readonly radius: number } | undefined {
  const determinant =
    2 *
    (first.x * (second.y - third.y) +
      second.x * (third.y - first.y) +
      third.x * (first.y - second.y));
  if (Math.abs(determinant) < 1e-9) {
    return undefined;
  }

  const firstSquare = first.x * first.x + first.y * first.y;
  const secondSquare = second.x * second.x + second.y * second.y;
  const thirdSquare = third.x * third.x + third.y * third.y;
  const x =
    (firstSquare * (second.y - third.y) +
      secondSquare * (third.y - first.y) +
      thirdSquare * (first.y - second.y)) /
    determinant;
  const y =
    (firstSquare * (third.x - second.x) +
      secondSquare * (first.x - third.x) +
      thirdSquare * (second.x - first.x)) /
    determinant;

  return {
    x,
    y,
    radius: Math.hypot(first.x - x, first.y - y)
  };
}

function arcPathData(
  start: SvgPoint,
  mid: SvgPoint,
  end: SvgPoint,
  circle: { readonly x: number; readonly y: number; readonly radius: number }
): string {
  const startAngle = Math.atan2(start.y - circle.y, start.x - circle.x);
  const midAngle = Math.atan2(mid.y - circle.y, mid.x - circle.x);
  const endAngle = Math.atan2(end.y - circle.y, end.x - circle.x);
  const counterclockwise = angleBetweenCounterclockwise(startAngle, midAngle, endAngle);
  const delta = counterclockwise ? normalizeAngle(endAngle - startAngle) : normalizeAngle(startAngle - endAngle);
  const largeArc = delta > Math.PI ? 1 : 0;
  const sweep = counterclockwise ? 1 : 0;

  return `M ${formatPoint(start)} A ${formatNumber(circle.radius)} ${formatNumber(circle.radius)} 0 ${largeArc} ${sweep} ${formatPoint(end)}`;
}

function angleBetweenCounterclockwise(start: number, middle: number, end: number): boolean {
  return normalizeAngle(middle - start) <= normalizeAngle(end - start);
}

function normalizeAngle(angle: number): number {
  return ((angle % TWO_PI) + TWO_PI) % TWO_PI;
}

function normalizeRotation(rotation: number): number {
  const normalized = ((rotation % 360) + 360) % 360;
  return normalized > 180 ? normalized - 360 : normalized;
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
  if (lines.length === 0) {
    return '';
  }
  const padding = ' '.repeat(spaces);
  return lines.map((line) => `${padding}${line}`).join('\n');
}

function formatPoint(point: SvgPoint): string {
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

function clamp(value: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, value));
}
