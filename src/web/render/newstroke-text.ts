import { NEWSTROKE_GLYPHS } from '../pixi/newstroke-glyphs.js';

const STROKE_FONT_SCALE = 1 / 21;
const FONT_OFFSET = -8;
const BASIC_LATIN_START = 0x20;
const FALLBACK_CODEPOINT = 0x3f;

export interface StrokeTextPoint {
  readonly x: number;
  readonly y: number;
}

export interface StrokeTextStroke {
  readonly points: readonly StrokeTextPoint[];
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

const ENCODED_GLYPHS = new Map<number, string>(NEWSTROKE_GLYPHS);
const DECODED_GLYPHS = new Map<number, Glyph>();

// KiCad CLI 在 SVG 中把文字导出为 NewStroke 单线字体路径。
// 这里只做字体几何布局，不依赖 SVG 或 PixiJS，保证各投影共享同一套字形规则。
export function layoutStrokeText(options: StrokeTextLayoutOptions): {
  readonly metrics: StrokeTextMetrics;
  readonly strokes: readonly StrokeTextStroke[];
} {
  const metrics = measureStrokeText(options.text, options.size);
  const anchor = options.anchor ?? { x: 0.5, y: 0.5 };
  const originX = -metrics.width * anchor.x;
  const originY = options.verticalAlign === 'baseline'
    ? 0
    : -metrics.height * anchor.y - metrics.minY;
  const strokes: StrokeTextStroke[] = [];
  let cursor = originX;

  for (const char of options.text) {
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

  return { metrics, strokes };
}

export function measureStrokeText(text: string, size: number): StrokeTextMetrics {
  let width = 0;
  let minY = Number.POSITIVE_INFINITY;
  let maxY = Number.NEGATIVE_INFINITY;

  for (const char of text) {
    const glyph = glyphFor(char);
    width += glyph.width * size;
    minY = Math.min(minY, glyph.minY);
    maxY = Math.max(maxY, glyph.maxY);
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

export function canRenderStrokeText(text: string): boolean {
  return [...text].every((char) => {
    const code = char.codePointAt(0);
    return code !== undefined && ENCODED_GLYPHS.has(code);
  });
}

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
