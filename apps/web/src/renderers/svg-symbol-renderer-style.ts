import type { FillStyle, StrokeStyle, SymbolIR, TextEffects } from "@kicad-interop/sdk";
import { kicadStrokeTextSizeMm } from "./newstroke-text.js";
import { clamp, formatNumber, formatPoint, type SvgAttr, type SvgAttrValue } from "./svg-utils.js";
import type { NormalizedSvgOptions, SvgPoint } from "./svg-symbol-renderer-types.js";

const DEFAULT_STROKE_WIDTH_MM = 0.1524;
const DEFAULT_TEXT_SIZE_MM = 1.27;
const TWO_PI = Math.PI * 2;

export function mergeTextAttrs(attrs: readonly SvgAttr[]): SvgAttr[] {
  const entries = new Map<string, SvgAttrValue>();
  for (const [name, value] of attrs) {
    entries.set(name, value);
  }
  return Array.from(entries.entries());
}

/**
 * 将 KiCad 文本字号转换为 SVG NewStroke 绘制字号。
 */
export function kicadTextFontSizeMm(sizeMm: number | undefined): number {
  return kicadStrokeTextSizeMm(sizeMm, DEFAULT_TEXT_SIZE_MM);
}

/**
 * 从属性列表中读取 fill 作为文本颜色，缺失时使用 fallback。
 */
export function textColor(attrs: readonly SvgAttr[], fallback: string): string {
  const fill = attrs.find(([name]) => name === 'fill')?.[1];
  return typeof fill === 'string' ? fill : fallback;
}

/**
 * 从属性列表中读取字符串属性值。
 */
export function attrString(attrs: readonly SvgAttr[], name: string): string | undefined {
  const value = attrs.find(([attrName]) => attrName === name)?.[1];
  return typeof value === 'string' ? value : undefined;
}

/**
 * 过滤 renderer 自己负责的文本属性，只保留语义和数据属性透传给 NewStroke SVG。
 */
export function semanticTextAttrs(attrs: readonly SvgAttr[]): SvgAttr[] {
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
export function shouldShowPinNames(symbol: SymbolIR, options: NormalizedSvgOptions): boolean {
  return options.showPinNames ?? symbol.pinNames?.hidden !== true;
}

/**
 * 判断是否显示 pin number，显式选项优先于 KiCad symbol 级隐藏设置。
 */
export function shouldShowPinNumbers(symbol: SymbolIR, options: NormalizedSvgOptions): boolean {
  return options.showPinNumbers ?? symbol.pinNumbers?.hidden !== true;
}

/**
 * 判断文本 effects 是否应隐藏，includeHiddenText 可覆盖该行为。
 */
export function isHiddenText(effects: TextEffects | undefined, options: NormalizedSvgOptions): boolean {
  return effects?.hidden === true && !options.includeHiddenText;
}

/**
 * 组合图元 stroke/fill SVG 属性。
 */
export function graphicStyleAttrs(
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
export function strokeAttrs(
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
export function fillAttrs(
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
export function fillType(fill: FillStyle | undefined): string {
  return fill?.type ?? 'none';
}

/**
 * 规范化 stroke 宽度，KiCad 的 0/default 使用项目默认线宽。
 */
export function strokeWidthMm(width: number | undefined): number {
  if (width === undefined || width === 0) {
    return DEFAULT_STROKE_WIDTH_MM;
  }
  return Math.max(0, width);
}

/**
 * 将 KiCad 线型转换为 SVG dasharray。
 */
export function strokeDashArray(type: string): string | undefined {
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
export function colorFromKiCad(color: readonly number[] | undefined, fallback: string): { readonly color: string; readonly alpha: number } {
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
export function alphaFromKiCad(color: readonly number[]): number {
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
export function rgbToHex(red: number, green: number, blue: number): string {
  return `#${[red, green, blue].map((value) => clamp(Math.round(value), 0, 255).toString(16).padStart(2, '0')).join('')}`;
}

/**
 * 将 KiCad justify 水平设置转换为 SVG text-anchor。
 */
export function textAnchor(justify: readonly string[] | undefined): string {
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
export function textAnchorFromAnchorX(anchorX: number): string {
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
export function anchorXFromTextAnchor(anchor: string | undefined): number {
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
export function dominantBaseline(justify: readonly string[] | undefined): string {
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
export function anchorYFromDominantBaseline(baseline: string | undefined): number {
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
export function dominantBaselineFromAnchorY(anchorY: number): string {
  if (anchorY <= 0) {
    return 'hanging';
  }
  if (anchorY >= 1) {
    return 'text-after-edge';
  }
  return 'central';
}

/**
 * 通过三点计算圆心和半径，三点近似共线时返回 undefined。
 */
export function circleFromThreePoints(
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
export function arcPathData(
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
export function angleBetweenCounterclockwise(start: number, middle: number, end: number): boolean {
  return normalizeAngle(middle - start) <= normalizeAngle(end - start);
}

/**
 * 将弧度角规整到 [0, 2π)。
 */
export function normalizeAngle(angle: number): number {
  return ((angle % TWO_PI) + TWO_PI) % TWO_PI;
}
