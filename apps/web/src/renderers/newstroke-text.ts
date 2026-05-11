import { BASIC_NEWSTROKE_GLYPHS } from '../pixi/newstroke-basic-glyphs.js';

export const DEFAULT_KICAD_TEXT_SIZE_MM = 1.27;
export const KICAD_NEWSTROKE_FONT_SCALE = 4 / 3;

// KiCad 10 导出的 SVG 会把透明 <text> 的 font-size 从 1.27mm 标成 1.6933mm，
// 但可见 NewStroke path 仍落在 1.27mm 的笔画盒内；这里把 glyph 坐标反向缩回
// 可见笔画尺寸，避免密集 pin number 按透明字体盒放大后压到相邻 pin 线。
const STROKE_FONT_SCALE = 1 / (21 * KICAD_NEWSTROKE_FONT_SCALE);
const FONT_OFFSET = -8;
const BASIC_LATIN_START = 0x20;
const FALLBACK_CODEPOINT = 0x3f;

export interface StrokeTextPoint {
  readonly x: number;
  readonly y: number;
}

export interface StrokeTextStroke {
  readonly points: readonly StrokeTextPoint[];
  readonly markup?: 'overline';
}

export interface StrokeTextMetrics {
  readonly width: number;
  readonly height: number;
  readonly minY: number;
  readonly maxY: number;
}

export interface StrokeTextLayoutOptions {
  readonly text: string;
  readonly size: number;
  readonly anchor?: { readonly x: number; readonly y: number };
  readonly verticalAlign?: 'visual' | 'baseline';
}

interface Glyph {
  readonly width: number;
  readonly strokes: readonly StrokeTextStroke[];
  readonly minY: number;
  readonly maxY: number;
}

interface TextSegment {
  readonly text: string;
  readonly overline: boolean;
}

const ENCODED_GLYPHS = new Map<number, string>(BASIC_NEWSTROKE_GLYPHS);
const DECODED_GLYPHS = new Map<number, Glyph>();
let fullGlyphSetLoaded = false;
let fullGlyphSetPromise: Promise<void> | undefined;

// KiCad CLI 在 SVG 中把文字导出为 NewStroke 单线字体路径。
// 这里只做字体几何布局，不依赖 SVG 或 PixiJS，保证各投影共享同一套字形规则。
/**
 * 布局 KiCad NewStroke 文本并输出笔画路径。
 *
 * @param options 文本、字号、锚点和垂直对齐策略；字号单位由调用方决定。
 * @returns 文本 metrics 与按锚点偏移后的笔画集合。
 */
export function layoutStrokeText(options: StrokeTextLayoutOptions): {
  readonly metrics: StrokeTextMetrics;
  readonly strokes: readonly StrokeTextStroke[];
} {
  const segments = parseKiCadTextSegments(options.text);
  const metrics = measureStrokeTextSegments(segments, options.size);
  const anchor = options.anchor ?? { x: 0.5, y: 0.5 };
  const originX = -metrics.width * anchor.x;
  const originY = options.verticalAlign === 'baseline'
    ? 0
    : -metrics.height * anchor.y - metrics.minY;
  const strokes: StrokeTextStroke[] = [];
  let cursor = originX;

  for (const segment of segments) {
    const segmentStartX = cursor;
    for (const char of segment.text) {
      const glyph = glyphFor(char);
      for (const stroke of glyph.strokes) {
        strokes.push({
          points: stroke.points.map((point) => ({
            x: cursor + point.x * options.size,
            y: originY + point.y * options.size
          }))
        });
      }
      cursor += glyph.width * options.size;
    }

    if (segment.overline && cursor > segmentStartX) {
      const y = originY + metrics.minY - options.size * 0.2;
      strokes.push({
        markup: 'overline',
        points: [
          { x: segmentStartX, y },
          { x: cursor, y }
        ]
      });
    }
  }

  return { metrics, strokes };
}

/**
 * 测量 KiCad NewStroke 文本的可见笔画尺寸。
 */
export function measureStrokeText(text: string, size: number): StrokeTextMetrics {
  return measureStrokeTextSegments(parseKiCadTextSegments(text), size);
}

/**
 * 将 KiCad 字号转换为 CLI SVG 透明 text 所使用的 NewStroke 字号。
 */
export function kicadStrokeTextSizeMm(sizeMm: number | undefined, fallbackMm = DEFAULT_KICAD_TEXT_SIZE_MM): number {
  const base = typeof sizeMm === 'number' && Number.isFinite(sizeMm) && sizeMm > 0 ? sizeMm : fallbackMm;
  return base * KICAD_NEWSTROKE_FONT_SCALE;
}

/**
 * 测量已解析文本段的宽高和可见 Y 轴范围。
 */
function measureStrokeTextSegments(segments: readonly TextSegment[], size: number): StrokeTextMetrics {
  let width = 0;
  let minY = Number.POSITIVE_INFINITY;
  let maxY = Number.NEGATIVE_INFINITY;

  for (const segment of segments) {
    for (const char of segment.text) {
      const glyph = glyphFor(char);
      width += glyph.width * size;
      minY = Math.min(minY, glyph.minY);
      maxY = Math.max(maxY, glyph.maxY);
    }
  }

  if (!Number.isFinite(minY) || !Number.isFinite(maxY)) {
    minY = -0.5;
    maxY = 0.5;
  }

  return {
    width,
    height: (maxY - minY) * size,
    minY: minY * size,
    maxY: maxY * size
  };
}

/**
 * 判断文本是否能完全由当前内置 NewStroke 字形表渲染。
 */
export function canRenderStrokeText(text: string): boolean {
  return parseKiCadTextSegments(text).flatMap((segment) => [...segment.text]).every((char) => {
    const code = char.codePointAt(0);
    return code !== undefined && ENCODED_GLYPHS.has(code);
  });
}

/**
 * 按需加载完整 KiCad NewStroke 字形集；基础 ASCII 文本不会触发该动态 chunk。
 */
export async function ensureStrokeGlyphCoverage(text: string): Promise<void> {
  if (canRenderStrokeText(text)) {
    return;
  }
  await loadFullStrokeGlyphSet();
}

/**
 * 预加载完整字形集，供 SVG 导出或非 ASCII 文本渲染前显式调用。
 */
export async function loadFullStrokeGlyphSet(): Promise<void> {
  if (fullGlyphSetLoaded) {
    return;
  }
  if (!fullGlyphSetPromise) {
    fullGlyphSetPromise = import('../pixi/newstroke-glyphs.js').then(async ({ loadNewstrokeGlyphs }) => {
      for (const [code, encoded] of await loadNewstrokeGlyphs()) {
        if (ENCODED_GLYPHS.get(code) !== encoded) {
          ENCODED_GLYPHS.set(code, encoded);
          DECODED_GLYPHS.delete(code);
        }
      }
      fullGlyphSetLoaded = true;
    });
  }
  await fullGlyphSetPromise;
}

/**
 * 解析 KiCad `~{...}` 上划线标记，未闭合标记按普通文本保留。
 */
function parseKiCadTextSegments(text: string): TextSegment[] {
  const segments: TextSegment[] = [];
  let index = 0;
  let plain = '';

  const flushPlain = (): void => {
    if (plain !== '') {
      segments.push({ text: plain, overline: false });
      plain = '';
    }
  };

  while (index < text.length) {
    if (text.startsWith('~{', index)) {
      const end = text.indexOf('}', index + 2);
      if (end === -1) {
        plain += text.slice(index);
        break;
      }

      flushPlain();
      const markedText = text.slice(index + 2, end);
      if (markedText !== '') {
        segments.push({ text: markedText, overline: true });
      }
      index = end + 1;
      continue;
    }

    const codePoint = text.codePointAt(index);
    if (codePoint === undefined) {
      break;
    }
    const char = String.fromCodePoint(codePoint);
    plain += char;
    index += char.length;
  }

  flushPlain();
  return segments.length > 0 ? segments : [{ text: '', overline: false }];
}

/**
 * 获取并缓存单个字符的解码字形，缺失字形退回到问号或空格。
 */
function glyphFor(char: string): Glyph {
  const code = char.codePointAt(0) ?? FALLBACK_CODEPOINT;
  const cached = DECODED_GLYPHS.get(code);
  if (cached) {
    return cached;
  }

  const encoded = ENCODED_GLYPHS.get(code) ?? ENCODED_GLYPHS.get(FALLBACK_CODEPOINT) ?? ENCODED_GLYPHS.get(BASIC_LATIN_START);
  if (!encoded) {
    return { width: 0, strokes: [], minY: -0.5, maxY: 0.5 };
  }

  const glyph = decodeGlyph(encoded);
  DECODED_GLYPHS.set(code, glyph);
  return glyph;
}

/**
 * 解码 NewStroke 压缩字形为归一化笔画点集和 metrics。
 */
function decodeGlyph(encoded: string): Glyph {
  const glyphStartX = (encoded.charCodeAt(0) - 82) * STROKE_FONT_SCALE;
  const glyphEndX = (encoded.charCodeAt(1) - 82) * STROKE_FONT_SCALE;
  const strokes: { points: StrokeTextPoint[] }[] = [{ points: [] }];
  let minY = Number.POSITIVE_INFINITY;
  let maxY = Number.NEGATIVE_INFINITY;

  for (let index = 2; index + 1 < encoded.length; index += 2) {
    const xChar = encoded[index]!;
    const yChar = encoded[index + 1]!;
    if (xChar === ' ' && yChar === 'R') {
      strokes.push({ points: [] });
      continue;
    }

    const point = {
      x: (xChar.charCodeAt(0) - 82) * STROKE_FONT_SCALE - glyphStartX,
      y: (yChar.charCodeAt(0) - 82 + FONT_OFFSET) * STROKE_FONT_SCALE
    };
    minY = Math.min(minY, point.y);
    maxY = Math.max(maxY, point.y);
    strokes[strokes.length - 1]!.points.push(point);
  }

  return {
    width: glyphEndX - glyphStartX,
    strokes: strokes.filter((stroke) => stroke.points.length > 0),
    minY: Number.isFinite(minY) ? minY : -0.5,
    maxY: Number.isFinite(maxY) ? maxY : 0.5
  };
}
