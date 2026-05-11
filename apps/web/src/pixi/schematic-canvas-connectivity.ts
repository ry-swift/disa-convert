import { Container, Graphics, Rectangle, type FederatedPointerEvent } from 'pixi.js';
import type { EditableSchematicElementRef, KicadPoint, StrokeStyle } from '@kicad-interop/sdk';
import { createSchematicViewport, schematicPointToScreenPoint } from '../renderers/schematic-layout.js';
import { screenBoundsFromPoints, type PixiScreenBounds } from './pixi-scene-utils.js';
import {
  DEFAULT_BUS_WIDTH_MM,
  DEFAULT_JUNCTION_DIAMETER_MM,
  DEFAULT_MARKER_SIZE_MM,
  DEFAULT_WIRE_WIDTH_MM,
  LABEL_COLOR,
  PIN_TEXT_COLOR,
  type SchematicCanvasMode,
  type SchematicElementSelectEvent,
  SYMBOL_COLOR,
  WIRE_COLOR
} from './schematic-canvas-types.js';
import { junctionRadiusPx, strokeWidth } from './schematic-canvas-style.js';
import { colorFromKiCad, createRoundedStrokeStyle as strokeStyle } from './pixi-drawing-utils.js';

export function drawPolyline(
  stage: Container,
  points: readonly KicadPoint[],
  stroke: StrokeStyle | undefined,
  viewport: ReturnType<typeof createSchematicViewport>,
  kind: 'wire' | 'bus'
): PixiScreenBounds | undefined {
  if (points.length < 2) {
    return undefined;
  }
  const firstPoint = points[0];
  if (!firstPoint) {
    return undefined;
  }
  const first = schematicPointToScreenPoint(firstPoint, viewport);
  const graphic = new Graphics().moveTo(first.x, first.y);
  let minX = first.x;
  let minY = first.y;
  let maxX = first.x;
  let maxY = first.y;
  for (let index = 1; index < points.length; index += 1) {
    const sourcePoint = points[index];
    if (!sourcePoint) {
      continue;
    }
    const point = schematicPointToScreenPoint(sourcePoint, viewport);
    graphic.lineTo(point.x, point.y);
    minX = Math.min(minX, point.x);
    minY = Math.min(minY, point.y);
    maxX = Math.max(maxX, point.x);
    maxY = Math.max(maxY, point.y);
  }
  graphic.stroke(strokeStyle(
    colorFromKiCad(stroke?.color, WIRE_COLOR),
    strokeWidth(stroke?.width, viewport.scale, kind === 'bus' ? DEFAULT_BUS_WIDTH_MM : DEFAULT_WIRE_WIDTH_MM)
  ));
  stage.addChild(graphic);

  return {
    x: minX - 4,
    y: minY - 4,
    width: maxX - minX + 8,
    height: maxY - minY + 8
  };
}

export function addSelectionOverlay(
  stage: Container,
  id: string,
  kind: string,
  x: number,
  y: number,
  width: number,
  height: number,
  mode: SchematicCanvasMode,
  selectedElementId: string,
  hoveredElementId: string,
  events: {
    readonly select: (event: SchematicElementSelectEvent) => void;
    readonly beginDrag: (ref: EditableSchematicElementRef, event: FederatedPointerEvent) => void;
    readonly hover: (id: string) => void;
  }
): void {
  const overlay = new Graphics().rect(x, y, Math.max(width, 8), Math.max(height, 8)).fill({ color: 0xffffff, alpha: 0.001 });
  overlay.eventMode = 'static';
  overlay.cursor = 'pointer';
  overlay.on('pointerdown', (event: FederatedPointerEvent) => {
    events.select({ id, kind });
    const ref = editableSchematicRef(kind, id);
    if (mode === 'editor' && ref) {
      events.beginDrag(ref, event);
    }
  });
  overlay.on('pointerover', () => {
    events.hover(id);
  });
  overlay.on('pointerout', () => {
    events.hover('');
  });
  stage.addChild(overlay);

  void selectedElementId;
  void hoveredElementId;
}

export function editableSchematicRef(kind: string, id: string): EditableSchematicElementRef | undefined {
  switch (kind) {
    case 'symbol-instance':
    case 'wire':
    case 'bus':
    case 'bus-entry':
    case 'label':
    case 'global-label':
    case 'hierarchical-label':
    case 'junction':
    case 'no-connect':
      return { kind, id };
    default:
      return undefined;
  }
}
