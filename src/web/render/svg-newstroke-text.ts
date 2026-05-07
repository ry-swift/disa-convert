import { layoutStrokeText, measureStrokeText } from './newstroke-text.js';

export type SvgStrokeTextAttrValue = string | number | boolean | undefined;
export type SvgStrokeTextAttr = readonly [name: string, value: SvgStrokeTextAttrValue];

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

/**
 * 生成带属性的 SVG 起始标签。
 */
function svgOpen(name: string, attrs: readonly SvgStrokeTextAttr[]): string {
  return `<${name}${renderAttrs(attrs)}>`;
}

/**
 * 生成自闭合 SVG 元素。
 */
function svgElement(name: string, attrs: readonly SvgStrokeTextAttr[]): string {
  return `<${name}${renderAttrs(attrs)}/>`;
}

/**
 * 渲染 SVG 属性并过滤 undefined/false，属性值会转义。
 */
function renderAttrs(attrs: readonly SvgStrokeTextAttr[]): string {
  const rendered = attrs
    .filter(([, value]) => value !== undefined && value !== false)
    .map(([name, value]) => `${name}="${escapeAttribute(String(value))}"`);
  return rendered.length > 0 ? ` ${rendered.join(' ')}` : '';
}

/**
 * 为多行 SVG 片段增加缩进。
 */
function indentLines(lines: readonly string[], spaces: number): string {
  const padding = ' '.repeat(spaces);
  return lines
    .filter((line) => line !== '')
    .flatMap((line) => line.split('\n'))
    .map((line) => `${padding}${line}`)
    .join('\n');
}

/**
 * 以四位小数以内格式化 SVG 数值，并消除负零。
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
 * 将旋转角规整到 [-180, 180]，减少 SVG transform 冗余。
 */
function normalizeRotation(rotation: number): number {
  const normalized = ((rotation % 360) + 360) % 360;
  return normalized > 180 ? normalized - 360 : normalized;
}
