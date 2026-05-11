import type { KicadAt, KicadGraphicItemAst, PinIR, PropertyIR, SymbolIR, TextEffects } from "@kicad-interop/sdk";
import { resolvePinStyleMarkers, type PinStyleMarker } from "./pin-style-markers.js";
import { renderSvgStrokeText } from "./svg-newstroke-text.js";
import { formatNumber, formatPoint, normalizeRotation, svgElement, type SvgAttr } from "./svg-utils.js";
import { DEFAULT_PIN_NAME_OFFSET_MM, pinEndPoint, pinNamePlacement, pinNumberPlacement } from "./symbol-layout.js";
import type { NormalizedSvgOptions, SvgPoint, SvgViewport } from "./svg-symbol-renderer-types.js";
import {
  anchorXFromTextAnchor,
  anchorYFromDominantBaseline,
  attrString,
  dominantBaseline,
  dominantBaselineFromAnchorY,
  isHiddenText,
  kicadTextFontSizeMm,
  mergeTextAttrs,
  semanticTextAttrs,
  shouldShowPinNames,
  shouldShowPinNumbers,
  strokeAttrs,
  textAnchor,
  textAnchorFromAnchorX,
  textColor
} from "./svg-symbol-renderer-style.js";

const DEFAULT_STROKE_WIDTH_MM = 0.1524;

export function renderGraphicText(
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
export function renderProperty(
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
export function renderPin(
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
export function renderPinStyleMarkers(
  pin: PinIR,
  start: SvgPoint,
  end: SvgPoint,
  color: string,
  options: NormalizedSvgOptions
): string[] {
  return resolvePinStyleMarkers(pin.graphicStyle, start, end)
    .map((marker) => renderPinStyleMarker(marker, color, options));
}

/**
 * 渲染单个 pin graphicStyle 标记。
 */
export function renderPinStyleMarker(
  marker: PinStyleMarker,
  color: string,
  options: NormalizedSvgOptions
): string {
  if (marker.kind === 'inverted-bubble') {
    return svgElement('circle', [
      ['data-kicad-kind', 'pin-style-marker'],
      ['data-pin-style', marker.style],
      ['cx', formatNumber(marker.center.x)],
      ['cy', formatNumber(marker.center.y)],
      ['r', formatNumber(marker.radius)],
      ['fill', options.theme.bodyFill],
      ...strokeAttrs(undefined, options, color)
    ]);
  }

  if (marker.kind === 'clock') {
    const [p1, end, p2] = marker.points;
    return svgElement('path', [
      ['data-kicad-kind', 'pin-style-marker'],
      ['data-pin-style', marker.style],
      ['d', `M ${formatPoint(p1)} L ${formatPoint(end)} L ${formatPoint(p2)}`],
      ...strokeAttrs(undefined, options, color),
      ['fill', 'none']
    ]);
  }

  return svgElement('path', [
    ['data-kicad-kind', 'pin-style-marker'],
    ['data-pin-style', marker.style],
    ['d', [
      `M ${formatNumber(marker.center.x - marker.halfSize)} ${formatNumber(marker.center.y - marker.halfSize)}`,
      `L ${formatNumber(marker.center.x + marker.halfSize)} ${formatNumber(marker.center.y + marker.halfSize)}`,
      `M ${formatNumber(marker.center.x + marker.halfSize)} ${formatNumber(marker.center.y - marker.halfSize)}`,
      `L ${formatNumber(marker.center.x - marker.halfSize)} ${formatNumber(marker.center.y + marker.halfSize)}`
    ].join(' ')],
    ...strokeAttrs(undefined, options, color),
    ['fill', 'none']
  ]);
}

/**
 * 渲染 no-connect 叉号标记，可用于 pin 类型或独立 no-connect。
 */
export function renderNoConnectMarker(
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
export function renderPinNumber(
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
export function renderPinName(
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
export function renderText(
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
export function renderTextAtSvgPoint(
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
