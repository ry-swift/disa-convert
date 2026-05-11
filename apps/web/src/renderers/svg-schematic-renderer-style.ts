import type { FillStyle, KicadAt, PropertyIR, StrokeStyle, TextEffects } from "@kicad-interop/sdk";
import type { SchematicViewport } from "./schematic-layout.js";
import { schematicPointToSvgPoint } from "./schematic-layout.js";
import { kicadStrokeTextSizeMm } from "./newstroke-text.js";
import { renderSvgStrokeText } from "./svg-newstroke-text.js";
import { clamp, formatNumber, normalizeRotation, type SvgAttr } from "./svg-utils.js";
import type { NormalizedSchematicOptions } from "./svg-schematic-renderer-types.js";

export const DEFAULT_WIRE_WIDTH_MM = 0.1524;
export const DEFAULT_BUS_WIDTH_MM = 0.3048;
export const DEFAULT_TEXT_SIZE_MM = 1.27;
export const DEFAULT_MARKER_SIZE_MM = 1.27;
export const DEFAULT_JUNCTION_DIAMETER_MM = 0.9144;

export function renderProperty(
  property: PropertyIR,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions,
  rotationOffset = 0,
  value = property.value
): string {
  if (!property.at || (property.hidden === true && !options.includeHiddenProperties)) {
    return '';
  }
  return renderText(value, property.at, property.effects, viewport, options, [
    ['data-kicad-kind', 'property'],
    ['data-kicad-id', property.id],
    ['data-property-key', property.key],
    ['fill', options.theme.label]
  ], rotationOffset);
}

/**
 * 渲染 schematic 文本，并根据实例旋转修正可读方向。
 */
export function renderText(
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

/**
 * 将 KiCad 文本字号转换为 NewStroke SVG 绘制字号。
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
 * 将 KiCad stroke 样式转换为 SVG stroke 属性。
 */
export function strokeAttrs(stroke: StrokeStyle | undefined, fallback: string): SvgAttr[] {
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

/**
 * 将 KiCad fill 样式转换为 SVG fill 属性。
 */
export function fillAttrs(fill: FillStyle | undefined, fallback: string): SvgAttr[] {
  if ((fill?.type ?? 'background') === 'none') {
    return [['fill', 'none']];
  }
  const color = colorFromKiCad(fill?.color, fallback);
  return [
    ['fill', color.color],
    ['fill-opacity', color.alpha === 1 ? undefined : formatNumber(color.alpha)]
  ];
}

/**
 * 规范化线宽，KiCad 0/default 时使用调用方 fallback。
 */
export function strokeWidthMm(width: number | undefined, fallback: number): number {
  if (width === undefined || width === 0) {
    return fallback;
  }
  return Math.max(0, width);
}

/**
 * 将 KiCad RGBA 数组转换为 SVG 十六进制颜色和 alpha。
 */
export function colorFromKiCad(color: readonly number[] | undefined, fallback: string): { readonly color: string; readonly alpha: number } {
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

/**
 * 将倒置文本旋转归零，保持原理图文字可读。
 */
export function normalizeReadableTextRotation(rotation: number): number {
  const normalized = normalizeRotation(rotation);
  return Math.abs(normalized) === 180 ? 0 : normalized;
}

/**
 * 根据 KiCad justify 和原始旋转计算 schematic 文本水平锚点。
 */
export function schematicTextAnchor(justify: readonly string[] | undefined, rawRotation: number): string {
  const mirrored = Math.abs(normalizeRotation(rawRotation)) === 180;
  if (justify?.includes('left')) {
    return mirrored ? 'end' : 'start';
  }
  if (justify?.includes('right')) {
    return mirrored ? 'start' : 'end';
  }
  return 'middle';
}

/**
 * 将 schematic 文本锚点转换为 NewStroke 0..1 锚点。
 */
export function schematicTextAnchorX(justify: readonly string[] | undefined, rawRotation: number): number {
  const anchor = schematicTextAnchor(justify, rawRotation);
  if (anchor === 'start') {
    return 0;
  }
  if (anchor === 'end') {
    return 1;
  }
  return 0.5;
}
