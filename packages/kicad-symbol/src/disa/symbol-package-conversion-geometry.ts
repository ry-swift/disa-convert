import type { KicadPoint } from '../index.js';
import type { BuildState, CircleGeometry, GeometryRef } from './symbol-package-conversion-state.js';
import { roundMm, toDisaPoint } from './symbol-package-conversion-state.js';

export function createPolycurveFromPoints(points: readonly KicadPoint[], state: BuildState): GeometryRef | undefined {
  if (points.length < 2) {
    return undefined;
  }

  const curveIds: string[] = [];
  for (let index = 1; index < points.length; index += 1) {
    const start = points[index - 1];
    const end = points[index];
    if (!start || !end) {
      continue;
    }

    const segmentId = state.ids.next();
    state.lineSegments.push({
      ID: segmentId,
      EndPoint: toDisaPoint(end),
      StartPoint: toDisaPoint(start)
    });
    curveIds.push(segmentId);
  }

  if (curveIds.length === 0) {
    return undefined;
  }

  const polycurveId = state.ids.next();
  state.polycurves.push({
    ID: polycurveId,
    Curve: curveIds
  });
  return { id: polycurveId, kind: 'curve' };
}

export function flattenBezierPoints(points: readonly KicadPoint[], tolerance: number): readonly KicadPoint[] {
  if (points.length < 2) {
    return points;
  }

  const flattened: KicadPoint[] = [points[0]!];
  let index = 1;
  for (; index + 2 < points.length; index += 3) {
    const start = flattened[flattened.length - 1]!;
    const control1 = points[index]!;
    const control2 = points[index + 1]!;
    const end = points[index + 2]!;
    const segmentPoints: KicadPoint[] = [];
    flattenCubicBezier(start, control1, control2, end, tolerance, segmentPoints);
    flattened.push(...segmentPoints);
  }
  for (; index < points.length; index += 1) {
    flattened.push(points[index]!);
  }
  return dedupeAdjacentPoints(flattened);
}

function flattenCubicBezier(
  start: KicadPoint,
  control1: KicadPoint,
  control2: KicadPoint,
  end: KicadPoint,
  tolerance: number,
  output: KicadPoint[],
  depth = 0
): void {
  if (depth >= 12 || cubicBezierFlatness(start, control1, control2, end) <= tolerance) {
    output.push(end);
    return;
  }

  const leftMid1 = midpoint(start, control1);
  const center = midpoint(control1, control2);
  const rightMid1 = midpoint(control2, end);
  const leftMid2 = midpoint(leftMid1, center);
  const rightMid2 = midpoint(center, rightMid1);
  const split = midpoint(leftMid2, rightMid2);

  flattenCubicBezier(start, leftMid1, leftMid2, split, tolerance, output, depth + 1);
  flattenCubicBezier(split, rightMid2, rightMid1, end, tolerance, output, depth + 1);
}

function cubicBezierFlatness(start: KicadPoint, control1: KicadPoint, control2: KicadPoint, end: KicadPoint): number {
  return Math.max(
    pointLineDistance(control1, start, end),
    pointLineDistance(control2, start, end)
  );
}

function pointLineDistance(point: KicadPoint, start: KicadPoint, end: KicadPoint): number {
  const dx = end.x - start.x;
  const dy = end.y - start.y;
  const length = Math.hypot(dx, dy);
  if (length === 0) {
    return Math.hypot(point.x - start.x, point.y - start.y);
  }
  return Math.abs(dy * point.x - dx * point.y + end.x * start.y - end.y * start.x) / length;
}

function midpoint(first: KicadPoint, second: KicadPoint): KicadPoint {
  return {
    x: (first.x + second.x) / 2,
    y: (first.y + second.y) / 2
  };
}

function dedupeAdjacentPoints(points: readonly KicadPoint[]): readonly KicadPoint[] {
  const result: KicadPoint[] = [];
  for (const point of points) {
    const previous = result[result.length - 1];
    if (!previous || previous.x !== point.x || previous.y !== point.y) {
      result.push(point);
    }
  }
  return result;
}

export function circleFromThreePoints(start: KicadPoint, mid: KicadPoint, end: KicadPoint): CircleGeometry | undefined {
  const determinant =
    2 *
    (start.x * (mid.y - end.y) +
      mid.x * (end.y - start.y) +
      end.x * (start.y - mid.y));
  if (Math.abs(determinant) < 1e-9) {
    return undefined;
  }

  const startSquare = start.x * start.x + start.y * start.y;
  const midSquare = mid.x * mid.x + mid.y * mid.y;
  const endSquare = end.x * end.x + end.y * end.y;
  const x =
    (startSquare * (mid.y - end.y) +
      midSquare * (end.y - start.y) +
      endSquare * (start.y - mid.y)) /
    determinant;
  const y =
    (startSquare * (end.x - mid.x) +
      midSquare * (start.x - end.x) +
      endSquare * (mid.x - start.x)) /
    determinant;

  return {
    center: { x, y },
    radius: Math.hypot(start.x - x, start.y - y)
  };
}
