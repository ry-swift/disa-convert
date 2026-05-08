export interface Bounds2D {
  readonly minX: number;
  readonly minY: number;
  readonly maxX: number;
  readonly maxY: number;
}

export interface Point2D {
  readonly x: number;
  readonly y: number;
}

export interface BoundsAccumulator {
  minX: number;
  minY: number;
  maxX: number;
  maxY: number;
  hasPoint: boolean;
}

/**
 * 创建单次遍历 bounds 累加器，避免热路径先收集临时点数组再二次扫描。
 */
export function createBoundsAccumulator(): BoundsAccumulator {
  return {
    minX: Number.POSITIVE_INFINITY,
    minY: Number.POSITIVE_INFINITY,
    maxX: Number.NEGATIVE_INFINITY,
    maxY: Number.NEGATIVE_INFINITY,
    hasPoint: false
  };
}

/**
 * 将有限二维点纳入 bounds；缺失、NaN 和 Infinity 坐标会被忽略。
 */
export function addBoundsPoint(accumulator: BoundsAccumulator, point: Point2D | undefined): void {
  if (!point || !Number.isFinite(point.x) || !Number.isFinite(point.y)) {
    return;
  }
  accumulator.minX = Math.min(accumulator.minX, point.x);
  accumulator.minY = Math.min(accumulator.minY, point.y);
  accumulator.maxX = Math.max(accumulator.maxX, point.x);
  accumulator.maxY = Math.max(accumulator.maxY, point.y);
  accumulator.hasPoint = true;
}

/**
 * 将点集按顺序纳入 bounds，供 polyline、bezier 和屏幕命中区域复用。
 */
export function addBoundsPoints(accumulator: BoundsAccumulator, points: readonly Point2D[]): void {
  for (const point of points) {
    addBoundsPoint(accumulator, point);
  }
}

/**
 * 将矩形范围纳入 bounds，输入可以是未排序的两个对角点。
 */
export function addBoundsBox(
  accumulator: BoundsAccumulator,
  first: Point2D | undefined,
  second: Point2D | undefined
): void {
  addBoundsPoint(accumulator, first);
  addBoundsPoint(accumulator, second);
}

/**
 * 输出最终 bounds；无有效点时返回调用方给定的稳定兜底值。
 */
export function finalizeBounds<TBounds extends Bounds2D>(
  accumulator: BoundsAccumulator,
  fallback: TBounds
): TBounds {
  if (!accumulator.hasPoint) {
    return fallback;
  }
  return {
    minX: accumulator.minX,
    minY: accumulator.minY,
    maxX: accumulator.maxX,
    maxY: accumulator.maxY
  } as TBounds;
}
