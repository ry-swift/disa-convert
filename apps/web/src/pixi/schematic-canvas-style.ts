import { kicadStrokeTextSizeMm } from './newstroke-font.js';
import { createKiCadFillStyle, kicadStrokeWidthPx } from './pixi-drawing-utils.js';
import {
  BODY_FILL,
  DEFAULT_JUNCTION_DIAMETER_MM,
  DEFAULT_TEXT_SIZE_MM,
  DEFAULT_WIRE_WIDTH_MM,
  SYMBOL_COLOR
} from './schematic-canvas-types.js';

export function junctionRadiusPx(diameterMm: number | undefined, scale: number): number {
  const diameter = Math.max(diameterMm ?? DEFAULT_JUNCTION_DIAMETER_MM, DEFAULT_JUNCTION_DIAMETER_MM);
  return (diameter / 2) * scale;
}

export function strokeWidth(width: number | undefined, scale: number, fallbackMm = DEFAULT_WIRE_WIDTH_MM): number {
  return kicadStrokeWidthPx(width, scale, fallbackMm);
}

export function fillStyle(type: string | undefined, color: readonly number[] | undefined) {
  return createKiCadFillStyle(type, color, {
    transparentFallback: BODY_FILL,
    outlineFallback: SYMBOL_COLOR,
    fillFallback: BODY_FILL
  });
}

export function kicadTextPx(sizeMm: number | undefined, scale: number): number {
  return kicadStrokeTextSizeMm(sizeMm, DEFAULT_TEXT_SIZE_MM) * scale;
}

export function strokeTextWidth(scale: number): number {
  return DEFAULT_WIRE_WIDTH_MM * scale;
}

export function schematicTextRotationRadians(rawRotation: number): number {
  return (normalizeReadableTextRotation(-rawRotation) * Math.PI) / 180;
}

export function normalizeReadableTextRotation(rotation: number): number {
  const normalized = normalizeRotationDegrees(rotation);
  return Math.abs(normalized) === 180 ? 0 : normalized;
}

export function schematicTextAnchorX(justify: readonly string[] | undefined, rawRotation: number): number {
  const mirrored = Math.abs(normalizeRotationDegrees(rawRotation)) === 180;
  if (justify?.includes('left')) {
    return mirrored ? 1 : 0;
  }
  if (justify?.includes('right')) {
    return mirrored ? 0 : 1;
  }
  return 0.5;
}

export function normalizeRotationDegrees(rotation: number): number {
  const rounded = Math.round(rotation);
  return ((rounded % 360) + 360) % 360;
}
