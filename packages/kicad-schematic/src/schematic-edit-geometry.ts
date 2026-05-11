import type { KicadAt, KicadPoint } from '@kicad-interop/core';
import type { EditableSchematicElementPatch } from './schematic-edit-types.js';

export function updatePolylinePoints(points: readonly KicadPoint[], patch: EditableSchematicElementPatch): readonly KicadPoint[] {
  if (patch.points) {
    return patch.points.map(roundPoint);
  }
  if (patch.pointIndex !== undefined && patch.point) {
    return points.map((point, index) => index === patch.pointIndex ? roundPoint(patch.point!) : point);
  }
  return points;
}

export function translatePoints(
  points: readonly KicadPoint[],
  delta: KicadPoint,
  pointIndex: number | undefined
): readonly KicadPoint[] {
  return points.map((point, index) => pointIndex === undefined || pointIndex === index ? translatePoint(point, delta) : point);
}

export function translateOptionalAt(at: KicadAt | undefined, delta: KicadPoint): KicadAt | undefined {
  return at ? translateAt(at, delta) : undefined;
}

export function translateAt(at: KicadAt, delta: KicadPoint): KicadAt {
  return {
    ...at,
    ...translatePoint(at, delta)
  };
}

export function translatePoint(point: KicadPoint, delta: KicadPoint): KicadPoint {
  return {
    x: roundCoordinate(point.x + delta.x),
    y: roundCoordinate(point.y + delta.y)
  };
}

export function roundAt(at: KicadAt): KicadAt {
  return {
    x: roundCoordinate(at.x),
    y: roundCoordinate(at.y),
    rotation: roundCoordinate(at.rotation)
  };
}

export function roundPoint(point: KicadPoint): KicadPoint {
  return {
    x: roundCoordinate(point.x),
    y: roundCoordinate(point.y)
  };
}

export function roundCoordinate(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

export function formatCoordinate(value: number): string {
  const rounded = roundCoordinate(value);
  if (Number.isInteger(rounded)) {
    return String(rounded);
  }
  return rounded.toFixed(4).replace(/0+$/, '').replace(/\.$/, '');
}

export function isFinitePoint(point: KicadPoint): boolean {
  return Number.isFinite(point.x) && Number.isFinite(point.y);
}

export function isFiniteAt(at: KicadAt): boolean {
  return isFinitePoint(at) && Number.isFinite(at.rotation);
}
