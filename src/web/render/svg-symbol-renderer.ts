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
import { kicadStrokeTextSizeMm } from './newstroke-text.js';
import { renderSvgStrokeText } from './svg-newstroke-text.js';
import {
  DEFAULT_PIN_NAME_OFFSET_MM,
  createSymbolLayout,
  pinEndPoint,
  pinNamePlacement,
  pinNumberPlacement,
  rectangleCorners
} from './symbol-layout.js';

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
const TWO_PI = Math.PI * 2;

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

/**
 * 合并 SVG renderer 选项并填充默认主题。
 */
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

/**
 * 根据 KiCad mm bounds 创建 SVG viewBox，并统一执行符号坐标 Y 轴翻转。
 */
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

/**
 * 按主题渲染背景；`none` 时返回空片段。
 */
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

/**
 * 按 KiCad 图元 kind 分派到具体 SVG 绘制函数。
 */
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

/**
 * 渲染 rectangle；零宽或零高退化为线段以匹配 KiCad 可见行为。
 */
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

/**
 * 渲染 polyline，存在填充时使用 polygon。
 */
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

/**
 * 渲染 circle，缺少中心或半径时跳过。
 */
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

/**
 * 渲染 arc；三点无法构圆时退化为折线。
 */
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

/**
 * 渲染 bezier；多余控制点按直线段收尾。
 */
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

/**
 * 渲染 text 图元，文本可见性由 effects 和 renderer 选项控制。
 */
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

/**
 * 渲染 symbol property，默认跳过隐藏属性。
 */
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

/**
 * 渲染 pin 主线、样式标记、no-connect 标记和可选编号/名称。
 */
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

/**
 * 根据 KiCad pin graphicStyle 渲染反相、时钟和 non_logic 标记。
 */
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

/**
 * 渲染 pin clock 三角标记，方向由 pin 主线向量决定。
 */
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

/**
 * 渲染 no-connect 叉号标记，可用于 pin 类型或独立 no-connect。
 */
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

/**
 * 渲染 pin number，并应用 KiCad 10 对编号间距的近似规则。
 */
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
  ], placement.rotation);
}

/**
 * 渲染 pin name，并根据 symbol 级 offset 放在 pin 外端。
 */
function renderPinName(
  pin: PinIR,
  symbol: SymbolIR,
  start: SvgPoint,
  end: SvgPoint,
  options: NormalizedSvgOptions
): string {
  const placement = pinNamePlacement(start, end, 1, symbol.pinNames?.offset ?? DEFAULT_PIN_NAME_OFFSET_MM);

  return renderTextAtSvgPoint(pin.name ?? '', { x: placement.x, y: placement.y }, 0, pin.nameEffects, options, [
    ['data-kicad-kind', 'pin-name'],
    ['data-pin-name', pin.name],
    ['fill', pin.hidden === true ? options.theme.hidden : options.theme.propertyText],
    ['dominant-baseline', dominantBaselineFromAnchorY(placement.anchor.y)],
    ['text-anchor', textAnchorFromAnchorX(placement.anchor.x)]
  ], placement.rotation);
}

/**
 * 渲染带 KiCad `at` 旋转语义的文本。
 */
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

/**
 * 在已转换的 SVG 点位上渲染 NewStroke 文本。
 */
function renderTextAtSvgPoint(
  value: string,
  point: SvgPoint,
  kicadRotation: number,
  effects: TextEffects | undefined,
  options: NormalizedSvgOptions,
  extraAttrs: readonly SvgAttr[],
  rotationOverride?: number
): string {
  if (isHiddenText(effects, options)) {
    return '';
  }

  const rotation = rotationOverride ?? normalizeRotation(-kicadRotation);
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

/**
 * 合并文本属性，后出现的同名属性覆盖前值。
 */
function mergeTextAttrs(attrs: readonly SvgAttr[]): SvgAttr[] {
  const entries = new Map<string, SvgAttrValue>();
  for (const [name, value] of attrs) {
    entries.set(name, value);
  }
  return Array.from(entries.entries());
}

/**
 * 将 KiCad 文本字号转换为 SVG NewStroke 绘制字号。
 */
function kicadTextFontSizeMm(sizeMm: number | undefined): number {
  return kicadStrokeTextSizeMm(sizeMm, DEFAULT_TEXT_SIZE_MM);
}

/**
 * 从属性列表中读取 fill 作为文本颜色，缺失时使用 fallback。
 */
function textColor(attrs: readonly SvgAttr[], fallback: string): string {
  const fill = attrs.find(([name]) => name === 'fill')?.[1];
  return typeof fill === 'string' ? fill : fallback;
}

/**
 * 从属性列表中读取字符串属性值。
 */
function attrString(attrs: readonly SvgAttr[], name: string): string | undefined {
  const value = attrs.find(([attrName]) => attrName === name)?.[1];
  return typeof value === 'string' ? value : undefined;
}

/**
 * 过滤 renderer 自己负责的文本属性，只保留语义和数据属性透传给 NewStroke SVG。
 */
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

/**
 * 判断是否显示 pin name，显式选项优先于 KiCad symbol 级隐藏设置。
 */
function shouldShowPinNames(symbol: SymbolIR, options: NormalizedSvgOptions): boolean {
  return options.showPinNames ?? symbol.pinNames?.hidden !== true;
}

/**
 * 判断是否显示 pin number，显式选项优先于 KiCad symbol 级隐藏设置。
 */
function shouldShowPinNumbers(symbol: SymbolIR, options: NormalizedSvgOptions): boolean {
  return options.showPinNumbers ?? symbol.pinNumbers?.hidden !== true;
}

/**
 * 判断文本 effects 是否应隐藏，includeHiddenText 可覆盖该行为。
 */
function isHiddenText(effects: TextEffects | undefined, options: NormalizedSvgOptions): boolean {
  return effects?.hidden === true && !options.includeHiddenText;
}

/**
 * 组合图元 stroke/fill SVG 属性。
 */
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

/**
 * 将 KiCad stroke 样式转换为 SVG stroke 属性。
 */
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

/**
 * 将 KiCad fill 样式转换为 SVG fill 属性。
 */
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

/**
 * 读取填充类型，缺失时按 none 处理。
 */
function fillType(fill: FillStyle | undefined): string {
  return fill?.type ?? 'none';
}

/**
 * 规范化 stroke 宽度，KiCad 的 0/default 使用项目默认线宽。
 */
function strokeWidthMm(width: number | undefined): number {
  if (width === undefined || width === 0) {
    return DEFAULT_STROKE_WIDTH_MM;
  }
  return Math.max(0, width);
}

/**
 * 将 KiCad 线型转换为 SVG dasharray。
 */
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

/**
 * 将 KiCad RGBA 数组转换为 SVG 十六进制颜色和 alpha。
 */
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

/**
 * 解析 KiCad alpha，兼容 0..1 与 0..255 两种输入。
 */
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

/**
 * 将 RGB 数值转换为十六进制颜色字符串。
 */
function rgbToHex(red: number, green: number, blue: number): string {
  return `#${[red, green, blue].map((value) => clamp(Math.round(value), 0, 255).toString(16).padStart(2, '0')).join('')}`;
}

/**
 * 将 KiCad justify 水平设置转换为 SVG text-anchor。
 */
function textAnchor(justify: readonly string[] | undefined): string {
  if (justify?.includes('left')) {
    return 'start';
  }
  if (justify?.includes('right')) {
    return 'end';
  }
  return 'middle';
}

/**
 * 将 0..1 水平锚点转换为 SVG text-anchor。
 */
function textAnchorFromAnchorX(anchorX: number): string {
  if (anchorX <= 0) {
    return 'start';
  }
  if (anchorX >= 1) {
    return 'end';
  }
  return 'middle';
}

/**
 * 将 SVG text-anchor 转回 NewStroke 布局锚点。
 */
function anchorXFromTextAnchor(anchor: string | undefined): number {
  if (anchor === 'start') {
    return 0;
  }
  if (anchor === 'end') {
    return 1;
  }
  return 0.5;
}

/**
 * 将 KiCad justify 垂直设置转换为 SVG dominant-baseline。
 */
function dominantBaseline(justify: readonly string[] | undefined): string {
  if (justify?.includes('top')) {
    return 'hanging';
  }
  if (justify?.includes('bottom')) {
    return 'text-after-edge';
  }
  return 'central';
}

/**
 * 将 dominant-baseline 转回 NewStroke 垂直锚点。
 */
function anchorYFromDominantBaseline(baseline: string | undefined): number {
  if (baseline === 'hanging') {
    return 0;
  }
  if (baseline === 'text-after-edge') {
    return 1;
  }
  return 0.5;
}

/**
 * 将 NewStroke 垂直锚点转换为 SVG dominant-baseline。
 */
function dominantBaselineFromAnchorY(anchorY: number): string {
  if (anchorY <= 0) {
    return 'hanging';
  }
  if (anchorY >= 1) {
    return 'text-after-edge';
  }
  return 'central';
}

/**
 * 归一化二维向量，零长度时使用向右方向兜底。
 */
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

/**
 * 通过三点计算圆心和半径，三点近似共线时返回 undefined。
 */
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

/**
 * 根据圆参数生成 SVG arc path，保证经过 start、mid、end 三点。
 */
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

/**
 * 判断 middle 是否位于 start 到 end 的逆时针角度区间内。
 */
function angleBetweenCounterclockwise(start: number, middle: number, end: number): boolean {
  return normalizeAngle(middle - start) <= normalizeAngle(end - start);
}

/**
 * 将弧度角规整到 [0, 2π)。
 */
function normalizeAngle(angle: number): number {
  return ((angle % TWO_PI) + TWO_PI) % TWO_PI;
}

/**
 * 将角度规整到 [-180, 180]，减少 SVG transform 冗余。
 */
function normalizeRotation(rotation: number): number {
  const normalized = ((rotation % 360) + 360) % 360;
  return normalized > 180 ? normalized - 360 : normalized;
}

/**
 * 生成带属性的 SVG 起始标签。
 */
function svgOpen(name: string, attrs: readonly SvgAttr[]): string {
  return `<${name}${renderAttrs(attrs)}>`;
}

/**
 * 生成自闭合 SVG 元素。
 */
function svgElement(name: string, attrs: readonly SvgAttr[]): string {
  return `<${name}${renderAttrs(attrs)}/>`;
}

/**
 * 渲染 SVG 属性并过滤 undefined/false，属性值会被转义。
 */
function renderAttrs(attrs: readonly SvgAttr[]): string {
  const rendered = attrs
    .filter(([, value]) => value !== undefined && value !== false)
    .map(([name, value]) => `${name}="${escapeAttribute(String(value))}"`);
  return rendered.length > 0 ? ` ${rendered.join(' ')}` : '';
}

/**
 * 为 SVG 片段增加固定空格缩进。
 */
function indentLines(lines: readonly string[], spaces: number): string {
  if (lines.length === 0) {
    return '';
  }
  const padding = ' '.repeat(spaces);
  return lines.map((line) => `${padding}${line}`).join('\n');
}

/**
 * 格式化 SVG 点坐标。
 */
function formatPoint(point: SvgPoint): string {
  return `${formatNumber(point.x)},${formatNumber(point.y)}`;
}

/**
 * 以最多四位小数格式化 SVG 数值，并消除负零。
 */
function formatNumber(value: number): string {
  const normalized = Object.is(value, -0) ? 0 : Math.round(value * 10000) / 10000;
  if (Number.isInteger(normalized)) {
    return String(normalized);
  }
  return normalized.toFixed(4).replace(/0+$/u, '').replace(/\.$/u, '');
}

/**
 * 转义 SVG 文本节点内容。
 */
function escapeText(value: string): string {
  return value
    .replace(/&/gu, '&amp;')
    .replace(/</gu, '&lt;')
    .replace(/>/gu, '&gt;');
}

/**
 * 转义 SVG 属性值，覆盖文本转义之外的引号字符。
 */
function escapeAttribute(value: string): string {
  return escapeText(value)
    .replace(/"/gu, '&quot;')
    .replace(/'/gu, '&apos;');
}

/**
 * 将数值限制在闭区间内。
 */
function clamp(value: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, value));
}
