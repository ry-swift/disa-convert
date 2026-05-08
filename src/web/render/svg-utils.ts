export type SvgAttrValue = string | number | boolean | undefined;
export type SvgAttr = readonly [name: string, value: SvgAttrValue];

export interface SvgPointLike {
  readonly x: number;
  readonly y: number;
}

/**
 * 生成带属性的 SVG 起始标签；属性统一经过过滤和转义，避免各 renderer 重复实现。
 */
export function svgOpen(name: string, attrs: readonly SvgAttr[]): string {
  return `<${name}${renderAttrs(attrs)}>`;
}

/**
 * 生成自闭合 SVG 元素。
 */
export function svgElement(name: string, attrs: readonly SvgAttr[]): string {
  return `<${name}${renderAttrs(attrs)}/>`;
}

/**
 * 为多行 SVG 片段增加缩进；空片段会被过滤，嵌套 SVG 字符串会逐行缩进。
 */
export function indentLines(lines: readonly string[], spaces: number): string {
  const padding = ' '.repeat(spaces);
  return lines
    .filter((line) => line !== '')
    .flatMap((line) => line.split('\n'))
    .map((line) => `${padding}${line}`)
    .join('\n');
}

/**
 * 格式化 SVG 点坐标。
 */
export function formatPoint(point: SvgPointLike): string {
  return `${formatNumber(point.x)},${formatNumber(point.y)}`;
}

/**
 * 以最多四位小数格式化 SVG 数值，并消除负零。
 */
export function formatNumber(value: number): string {
  const normalized = Object.is(value, -0) ? 0 : Math.round(value * 10000) / 10000;
  if (Number.isInteger(normalized)) {
    return String(normalized);
  }
  return normalized.toFixed(4).replace(/0+$/u, '').replace(/\.$/u, '');
}

/**
 * 转义 SVG 文本节点内容。
 */
export function escapeText(value: string): string {
  return stripInvalidXmlChars(value)
    .replace(/&/gu, '&amp;')
    .replace(/</gu, '&lt;')
    .replace(/>/gu, '&gt;');
}

/**
 * 转义 SVG 属性值，覆盖文本转义之外的引号字符。
 */
export function escapeAttribute(value: string): string {
  return escapeText(value)
    .replace(/"/gu, '&quot;')
    .replace(/'/gu, '&apos;');
}

/**
 * 清洗 SVG URL 属性值；不安全协议返回 undefined，由属性渲染器直接丢弃该属性。
 */
export function sanitizeSvgUrl(value: string): string | undefined {
  const trimmed = value.trim();
  if (trimmed.length === 0 || trimmed.startsWith('//')) {
    return undefined;
  }

  const protocolMatch = /^[a-zA-Z][a-zA-Z0-9+.-]*:/u.exec(trimmed);
  if (!protocolMatch) {
    return trimmed;
  }

  const protocol = protocolMatch[0].toLowerCase();
  return protocol === 'http:' || protocol === 'https:' || protocol === 'mailto:'
    ? trimmed
    : undefined;
}

/**
 * 将旋转角规整到 [-180, 180]，减少 SVG transform 冗余。
 */
export function normalizeRotation(rotation: number): number {
  const normalized = ((rotation % 360) + 360) % 360;
  return normalized > 180 ? normalized - 360 : normalized;
}

/**
 * 将数值限制在闭区间内。
 */
export function clamp(value: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, value));
}

function renderAttrs(attrs: readonly SvgAttr[]): string {
  const rendered = attrs
    .flatMap(([name, value]) => {
      if (value === undefined || value === false) {
        return [];
      }

      const attrValue = isUrlAttr(name) ? sanitizeSvgUrl(String(value)) : String(value);
      return attrValue === undefined ? [] : [`${name}="${escapeAttribute(attrValue)}"`];
    });
  return rendered.length > 0 ? ` ${rendered.join(' ')}` : '';
}

function isUrlAttr(name: string): boolean {
  return name === 'href' || name === 'xlink:href';
}

function stripInvalidXmlChars(value: string): string {
  return value.replace(/[\u0000-\u0008\u000B\u000C\u000E-\u001F\u007F]/gu, '');
}
