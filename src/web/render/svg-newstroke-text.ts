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

function textAnchorFromAnchor(anchorX: number): string {
  if (anchorX <= 0) {
    return 'start';
  }
  if (anchorX >= 1) {
    return 'end';
  }
  return 'middle';
}

function svgOpen(name: string, attrs: readonly SvgStrokeTextAttr[]): string {
  return `<${name}${renderAttrs(attrs)}>`;
}

function svgElement(name: string, attrs: readonly SvgStrokeTextAttr[]): string {
  return `<${name}${renderAttrs(attrs)}/>`;
}

function renderAttrs(attrs: readonly SvgStrokeTextAttr[]): string {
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
