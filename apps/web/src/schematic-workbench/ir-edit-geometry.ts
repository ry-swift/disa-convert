import type { KicadAt, KicadPoint } from '@kicad-interop/sdk';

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

export function isFinitePoint(point: KicadPoint): boolean {
  return Number.isFinite(point.x) && Number.isFinite(point.y);
}

export function isFiniteAt(at: KicadAt): boolean {
  return isFinitePoint(at) && Number.isFinite(at.rotation);
}
