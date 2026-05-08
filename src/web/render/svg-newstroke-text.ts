import { layoutStrokeText, measureStrokeText } from './newstroke-text.js';
import {
  escapeText,
  formatNumber,
  indentLines,
  normalizeRotation,
  svgElement,
  svgOpen,
  type SvgAttr,
  type SvgAttrValue
} from './svg-utils.js';

export type SvgStrokeTextAttrValue = SvgAttrValue;
export type SvgStrokeTextAttr = SvgAttr;

export interface SvgStrokeTextOptions {
  readonly text: string;
  readonly x: number;
  readonly y: number;
  readonly fontSize: number;
  readonly color: string;
  readonly lineWidth: number;
  readonly anchor?: { readonly x: number; readonly y: number };
  readonly verticalAlign?: 'visual' | 'baseline';
  readonly rotation?: number;
  readonly extraAttrs?: readonly SvgStrokeTextAttr[];
}

/**
 * 将 KiCad NewStroke 文本渲染为 SVG 透明 text 加可见 path 的组合。
 */
export function renderSvgStrokeText(options: SvgStrokeTextOptions): string {
  const anchor = options.anchor ?? { x: 0.5, y: 0.5 };
  const metrics = measureStrokeText(options.text, options.fontSize);
  const layout = layoutStrokeText({
    text: options.text,
    size: options.fontSize,
    anchor,
    ...(options.verticalAlign ? { verticalAlign: options.verticalAlign } : {})
  });
  const hiddenText = `${svgOpen('text', [
    ['x', formatNumber(options.x)],
    ['y', formatNumber(options.y)],
    ['textLength', formatNumber(metrics.width)],
    ['font-size', formatNumber(options.fontSize)],
    ['lengthAdjust', 'spacingAndGlyphs'],
    ['text-anchor', textAnchorFromAnchor(anchor.x)],
    ['opacity', 0],
    ['stroke-opacity', 0],
    ...(options.extraAttrs ?? [])
  ])}${escapeText(options.text)}</text>`;
  const paths = layout.strokes.map((stroke) => svgElement('path', [
    ['d', strokePathData(stroke.points, options.x, options.y)],
    ['data-kicad-text-markup', stroke.markup]
  ]));
  const strokedText = [
    svgOpen('g', [
      ['class', 'stroked-text'],
      ['fill', 'none'],
      ['stroke', options.color],
      ['stroke-width', formatNumber(options.lineWidth)],
      ['stroke-linecap', 'round'],
      ['stroke-linejoin', 'round']
    ]),
    `  <desc>${escapeText(options.text)}</desc>`,
    indentLines(paths, 2),
    '</g>'
  ].join('\n');
  const body = [hiddenText, strokedText].join('\n');
  const rotation = normalizeRotation(options.rotation ?? 0);

  if (rotation === 0) {
    return body;
  }

  return [
    svgOpen('g', [['transform', `rotate(${formatNumber(rotation)} ${formatNumber(options.x)} ${formatNumber(options.y)})`]]),
    indentLines([body], 2),
    '</g>'
  ].join('\n');
}

/**
 * 将一条笔画点列转换为 SVG path `d` 属性。
 */
function strokePathData(points: readonly { readonly x: number; readonly y: number }[], x: number, y: number): string {
  const [first, ...rest] = points;
  if (!first) {
    return '';
  }
  return [
    `M ${formatNumber(x + first.x)} ${formatNumber(y + first.y)}`,
    ...rest.map((point) => `L ${formatNumber(x + point.x)} ${formatNumber(y + point.y)}`)
  ].join(' ');
}

/**
 * 将 0..1 水平锚点映射为 SVG text-anchor。
 */
function textAnchorFromAnchor(anchorX: number): string {
  if (anchorX <= 0) {
    return 'start';
  }
  if (anchorX >= 1) {
    return 'end';
  }
  return 'middle';
}
