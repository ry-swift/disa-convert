import type { KicadPoint } from '../../kicad/index.js';

export type PinStyleMarker =
  | {
    readonly kind: 'inverted-bubble';
    readonly style: string;
    readonly center: KicadPoint;
    readonly radius: number;
  }
  | {
    readonly kind: 'clock';
    readonly style: string;
    readonly points: readonly [KicadPoint, KicadPoint, KicadPoint];
  }
  | {
    readonly kind: 'non-logic';
    readonly style: string;
    readonly center: KicadPoint;
    readonly halfSize: number;
  };

const INVERTED_BUBBLE_RADIUS_MM = 0.635;
const CLOCK_MARKER_SIZE_MM = 1.016;
const CLOCK_MARKER_HALF_WIDTH_RATIO = 0.55;
const NON_LOGIC_MARKER_HALF_SIZE_MM = 0.762;
const LOW_POLARITY_STYLES = new Set(['input_low', 'output_low', 'clock_low']);
const CLOCK_STYLES = new Set(['clock', 'inverted_clock', 'clock_low', 'edge_clock_high']);

/**
 * 根据 KiCad pin graphicStyle 计算 renderer 无关的样式标记几何。
 *
 * @param style KiCad pin 图形样式，例如 inverted、clock、non_logic。
 * @param start pin 的连接端点，坐标单位由调用方决定。
 * @param end pin 的符号端点，坐标单位由调用方决定。
 * @param unitScale 将 mm 标记尺寸转换到调用方坐标单位的比例，SVG 使用 1，PixiJS 使用 viewport scale。
 */
export function resolvePinStyleMarkers(
  style: string,
  start: KicadPoint,
  end: KicadPoint,
  unitScale = 1
): readonly PinStyleMarker[] {
  const markers: PinStyleMarker[] = [];

  if (style.includes('inverted') || LOW_POLARITY_STYLES.has(style)) {
    markers.push({
      kind: 'inverted-bubble',
      style,
      center: end,
      radius: INVERTED_BUBBLE_RADIUS_MM * unitScale
    });
  }

  if (style.includes('clock') || CLOCK_STYLES.has(style)) {
    markers.push({
      kind: 'clock',
      style,
      points: clockMarkerPoints(start, end, unitScale)
    });
  }

  if (style === 'non_logic') {
    markers.push({
      kind: 'non-logic',
      style,
      center: end,
      halfSize: NON_LOGIC_MARKER_HALF_SIZE_MM * unitScale
    });
  }

  return markers;
}

function clockMarkerPoints(start: KicadPoint, end: KicadPoint, unitScale: number): readonly [KicadPoint, KicadPoint, KicadPoint] {
  const vector = normalizeVector({ x: end.x - start.x, y: end.y - start.y });
  const normal = { x: -vector.y, y: vector.x };
  const size = CLOCK_MARKER_SIZE_MM * unitScale;
  const base = {
    x: end.x - vector.x * size,
    y: end.y - vector.y * size
  };

  return [
    {
      x: base.x + normal.x * size * CLOCK_MARKER_HALF_WIDTH_RATIO,
      y: base.y + normal.y * size * CLOCK_MARKER_HALF_WIDTH_RATIO
    },
    end,
    {
      x: base.x - normal.x * size * CLOCK_MARKER_HALF_WIDTH_RATIO,
      y: base.y - normal.y * size * CLOCK_MARKER_HALF_WIDTH_RATIO
    }
  ];
}

function normalizeVector(vector: KicadPoint): KicadPoint {
  const length = Math.hypot(vector.x, vector.y);
  if (length === 0) {
    return { x: 1, y: 0 };
  }
  return {
    x: vector.x / length,
    y: vector.y / length
  };
}
