import type { KicadGraphicItemAst } from "@kicad-interop/sdk";
import { formatNumber, formatPoint, svgElement } from "./svg-utils.js";
import { rectangleCorners } from "./symbol-layout.js";
import type { NormalizedSvgOptions, SvgViewport } from "./svg-symbol-renderer-types.js";
import { renderGraphicText } from "./svg-symbol-renderer-elements.js";
import { arcPathData, circleFromThreePoints, fillAttrs, fillType, graphicStyleAttrs, strokeAttrs, strokeWidthMm } from "./svg-symbol-renderer-style.js";

export function renderGraphic(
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
export function renderRectangle(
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
export function renderPolyline(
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
export function renderCircle(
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
export function renderArc(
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
export function renderBezier(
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
