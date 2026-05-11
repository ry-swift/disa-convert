import { Container, Graphics } from 'pixi.js';
import type { KicadAt, KicadGraphicItemAst, KicadPoint, PinIR, PropertyIR, StrokeStyle, SymbolIR, SymbolUnitIR } from '@kicad-interop/sdk';
import { resolvePinStyleMarkers } from '../renderers/pin-style-markers.js';
import { visibleSchematicPropertyValue } from '../renderers/schematic-symbol-display.js';
import { DEFAULT_PIN_NAME_OFFSET_MM, pinEndPoint, pinNamePlacement, pinNumberPlacement, rectangleCorners } from '../renderers/symbol-layout.js';
import { createSchematicViewport, schematicPointToScreenPoint, transformSchematicLocalPoint } from '../renderers/schematic-layout.js';
import type { SchematicViewportState } from './schematic-viewport.js';
import { drawStrokeText } from './newstroke-font.js';
import {
  screenBoundsFromPoints,
  type PixiScreenBounds
} from './pixi-scene-utils.js';
import {
  angleBetweenCounterclockwise,
  circleFromThreePoints,
  colorFromKiCad,
  createRoundedStrokeStyle as strokeStyle
} from './pixi-drawing-utils.js';
import {
  BODY_FILL,
  LABEL_COLOR,
  PIN_NO_CONNECT_MARKER_HALF_SIZE_MM,
  PIN_TEXT_COLOR,
  SYMBOL_COLOR
} from './schematic-canvas-types.js';
import {
  fillStyle,
  kicadTextPx,
  schematicTextAnchorX,
  schematicTextRotationRadians,
  strokeTextWidth,
  strokeWidth
} from './schematic-canvas-style.js';

export function drawSymbolInstance(
  stage: Container,
  symbol: SymbolIR,
  units: readonly SymbolUnitIR[],
  at: KicadAt,
  viewport: ReturnType<typeof createSchematicViewport>
): PixiScreenBounds {
  const screenPoints: KicadPoint[] = [];
  const transform = (point: KicadPoint): KicadPoint => {
    const screenPoint = schematicPointToScreenPoint(transformSchematicLocalPoint(point, at), viewport);
    screenPoints.push(screenPoint);
    return screenPoint;
  };

  for (const graphic of units.flatMap((unit) => unit.graphics)) {
    drawSymbolGraphic(stage, graphic.ast, transform, viewport.scale, at.rotation, screenPoints);
  }
  for (const pin of units.flatMap((unit) => unit.pins)) {
    drawSymbolPin(stage, symbol, pin, transform, viewport.scale, screenPoints);
  }

  return screenBoundsFromPoints(screenPoints, Math.max(10, viewport.scale * 1.27), { x: 0, y: 0, width: 1, height: 1 });
}

export function drawMissingSymbol(stage: Container, point: KicadPoint): PixiScreenBounds {
  const size = 20;
  const graphic = new Graphics()
    .rect(point.x - size / 2, point.y - size / 2, size, size)
    .moveTo(point.x - size / 2, point.y - size / 2)
    .lineTo(point.x + size / 2, point.y + size / 2)
    .moveTo(point.x + size / 2, point.y - size / 2)
    .lineTo(point.x - size / 2, point.y + size / 2)
    .stroke(strokeStyle(SYMBOL_COLOR, 1.5));
  stage.addChild(graphic);
  return { x: point.x - size / 2, y: point.y - size / 2, width: size, height: size };
}

function drawSymbolGraphic(
  stage: Container,
  graphic: KicadGraphicItemAst,
  transform: (point: KicadPoint) => KicadPoint,
  scale: number,
  instanceRotation: number,
  screenPoints: KicadPoint[]
): void {
  const color = colorFromKiCad(graphic.stroke?.color, SYMBOL_COLOR);
  switch (graphic.kind) {
    case 'rectangle':
      drawSymbolRectangle(stage, graphic, transform, scale, color);
      break;
    case 'polyline':
      drawSymbolPolyline(stage, graphic.points, transform, strokeWidth(graphic.stroke?.width, scale), graphic.fill?.type === 'outline', color);
      break;
    case 'bezier':
      drawSymbolBezier(stage, graphic.points, transform, strokeWidth(graphic.stroke?.width, scale), graphic.fill?.type === 'outline', color);
      break;
    case 'circle':
      if (graphic.center && graphic.radius !== undefined) {
        const center = transform(graphic.center);
        const radius = graphic.radius * scale;
        screenPoints.push(
          { x: center.x - radius, y: center.y - radius },
          { x: center.x + radius, y: center.y + radius }
        );
        const circle = new Graphics()
          .circle(center.x, center.y, radius)
          .fill(fillStyle(graphic.fill?.type, graphic.fill?.color))
          .stroke(strokeStyle(color, strokeWidth(graphic.stroke?.width, scale)));
        stage.addChild(circle);
      }
      break;
    case 'arc':
      drawSymbolArc(stage, graphic, transform, strokeWidth(graphic.stroke?.width, scale), color);
      break;
    case 'text':
      drawSymbolGraphicText(stage, graphic, transform, scale, instanceRotation);
      break;
  }
}

function drawSymbolRectangle(
  stage: Container,
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'rectangle' }>,
  transform: (point: KicadPoint) => KicadPoint,
  scale: number,
  color: number
): void {
  const rect = rectangleCorners(graphic);
  if (!rect) {
    return;
  }
  const corners = [
    transform({ x: rect.x, y: rect.y }),
    transform({ x: rect.x + rect.width, y: rect.y }),
    transform({ x: rect.x + rect.width, y: rect.y + rect.height }),
    transform({ x: rect.x, y: rect.y + rect.height })
  ];
  const [first, ...rest] = corners;
  if (!first) {
    return;
  }
  const shape = new Graphics().moveTo(first.x, first.y);
  for (const point of rest) {
    shape.lineTo(point.x, point.y);
  }
  shape.closePath().fill(fillStyle(graphic.fill?.type, graphic.fill?.color)).stroke(strokeStyle(color, strokeWidth(graphic.stroke?.width, scale)));
  stage.addChild(shape);
}

function drawSymbolPolyline(
  stage: Container,
  points: readonly KicadPoint[],
  transform: (point: KicadPoint) => KicadPoint,
  width: number,
  closedFill: boolean,
  color: number
): void {
  if (points.length < 2) {
    return;
  }
  const [first, ...rest] = points;
  if (!first) {
    return;
  }
  const start = transform(first);
  const line = new Graphics().moveTo(start.x, start.y);
  for (const point of rest) {
    const next = transform(point);
    line.lineTo(next.x, next.y);
  }
  if (closedFill && points.length >= 3) {
    line.closePath().fill({ color, alpha: 1 });
  }
  line.stroke(strokeStyle(color, width));
  stage.addChild(line);
}

function drawSymbolBezier(
  stage: Container,
  points: readonly KicadPoint[],
  transform: (point: KicadPoint) => KicadPoint,
  width: number,
  closedFill: boolean,
  color: number
): void {
  if (points.length < 4) {
    drawSymbolPolyline(stage, points, transform, width, closedFill, color);
    return;
  }
  const curve = new Graphics();
  const start = transform(points[0]!);
  curve.moveTo(start.x, start.y);
  for (let index = 1; index + 2 < points.length; index += 3) {
    const control1 = transform(points[index]!);
    const control2 = transform(points[index + 1]!);
    const end = transform(points[index + 2]!);
    curve.bezierCurveTo(control1.x, control1.y, control2.x, control2.y, end.x, end.y);
  }
  if (closedFill) {
    curve.closePath().fill({ color, alpha: 1 });
  }
  curve.stroke(strokeStyle(color, width));
  stage.addChild(curve);
}

function drawSymbolArc(
  stage: Container,
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'arc' }>,
  transform: (point: KicadPoint) => KicadPoint,
  width: number,
  color: number
): void {
  if (!graphic.start || !graphic.mid || !graphic.end) {
    return;
  }
  const start = transform(graphic.start);
  const mid = transform(graphic.mid);
  const end = transform(graphic.end);
  const circle = circleFromThreePoints(start, mid, end);
  if (!circle) {
    drawSymbolPolyline(stage, [graphic.start, graphic.mid, graphic.end], transform, width, false, color);
    return;
  }
  const startAngle = Math.atan2(start.y - circle.y, start.x - circle.x);
  const midAngle = Math.atan2(mid.y - circle.y, mid.x - circle.x);
  const endAngle = Math.atan2(end.y - circle.y, end.x - circle.x);
  const counterclockwise = angleBetweenCounterclockwise(startAngle, midAngle, endAngle);
  const arc = new Graphics()
    .moveTo(start.x, start.y)
    .arc(circle.x, circle.y, circle.radius, startAngle, endAngle, counterclockwise)
    .stroke(strokeStyle(color, width));
  stage.addChild(arc);
}

function drawSymbolGraphicText(
  stage: Container,
  graphic: Extract<KicadGraphicItemAst, { readonly kind: 'text' }>,
  transform: (point: KicadPoint) => KicadPoint,
  scale: number,
  instanceRotation: number
): void {
  if (!graphic.at || graphic.effects?.hidden) {
    return;
  }
  const point = transform(graphic.at);
  const fontSize = kicadTextPx(graphic.effects?.font?.size?.y, scale);
  drawStrokeText(stage, {
    text: graphic.value,
    x: point.x,
    y: point.y,
    size: fontSize,
    color: LABEL_COLOR,
    anchor: { x: 0.5, y: 0.5 },
    rotation: (-(graphic.at.rotation + instanceRotation) * Math.PI) / 180,
    lineWidth: strokeTextWidth(scale)
  });
}

function drawSymbolPin(
  stage: Container,
  symbol: SymbolIR,
  pin: PinIR,
  transform: (point: KicadPoint) => KicadPoint,
  scale: number,
  screenPoints: KicadPoint[]
): void {
  if (!pin.at || pin.length === undefined || pin.hidden === true) {
    return;
  }
  const start = transform(pin.at);
  const end = transform(pinEndPoint(pin.at, pin.length));
  screenPoints.push(start, end);
  stage.addChild(new Graphics().moveTo(start.x, start.y).lineTo(end.x, end.y).stroke(strokeStyle(SYMBOL_COLOR, strokeWidth(0, scale))));
  drawPinStyleMarkers(stage, pin.graphicStyle, start, end, scale, SYMBOL_COLOR);

  if (pin.electricalType === 'no_connect') {
    drawPinNoConnectMarker(stage, start, scale, SYMBOL_COLOR);
  }
  if (shouldDrawPinNumber(symbol, pin)) {
    const pinNumber = pin.number ?? '';
    const fontSize = kicadTextPx(pin.numberEffects?.font?.size?.y, scale);
    const placement = pinNumberPlacement(start, end, scale, pin.numberEffects?.font?.size?.y);
    drawStrokeText(stage, {
      text: pinNumber,
      x: placement.x,
      y: placement.y,
      size: fontSize,
      color: PIN_TEXT_COLOR,
      anchor: placement.anchor,
      rotation: (placement.rotation * Math.PI) / 180,
      lineWidth: strokeTextWidth(scale)
    });
  }
  if (shouldDrawPinName(symbol, pin)) {
    const pinName = pin.name ?? '';
    const fontSize = kicadTextPx(pin.nameEffects?.font?.size?.y, scale);
    const placement = pinNamePlacement(start, end, scale, symbol.pinNames?.offset ?? DEFAULT_PIN_NAME_OFFSET_MM);
    drawStrokeText(stage, {
      text: pinName,
      x: placement.x,
      y: placement.y,
      size: fontSize,
      color: LABEL_COLOR,
      anchor: placement.anchor,
      rotation: (placement.rotation * Math.PI) / 180,
      lineWidth: strokeTextWidth(scale)
    });
  }
}

function drawPinStyleMarkers(
  stage: Container,
  style: string,
  start: KicadPoint,
  end: KicadPoint,
  scale: number,
  color: number
): void {
  for (const marker of resolvePinStyleMarkers(style, start, end, scale)) {
    if (marker.kind === 'inverted-bubble') {
      stage.addChild(new Graphics()
        .circle(marker.center.x, marker.center.y, marker.radius)
        .fill({ color: BODY_FILL, alpha: 1 })
        .stroke(strokeStyle(color, strokeWidth(0, scale))));
    }

    if (marker.kind === 'clock') {
      const [first, tip, last] = marker.points;
      stage.addChild(new Graphics()
        .moveTo(first.x, first.y)
        .lineTo(tip.x, tip.y)
        .lineTo(last.x, last.y)
        .stroke(strokeStyle(color, strokeWidth(0, scale))));
    }

    if (marker.kind === 'non-logic') {
      stage.addChild(new Graphics()
        .moveTo(marker.center.x - marker.halfSize, marker.center.y - marker.halfSize)
        .lineTo(marker.center.x + marker.halfSize, marker.center.y + marker.halfSize)
        .moveTo(marker.center.x + marker.halfSize, marker.center.y - marker.halfSize)
        .lineTo(marker.center.x - marker.halfSize, marker.center.y + marker.halfSize)
        .stroke(strokeStyle(color, strokeWidth(0, scale))));
    }
  }
}

function shouldDrawPinNumber(symbol: SymbolIR, pin: PinIR): boolean {
  return symbol.pinNumbers?.hidden !== true && pin.hidden !== true && pin.number !== undefined && pin.number !== '' && pin.numberEffects?.hidden !== true;
}

function shouldDrawPinName(symbol: SymbolIR, pin: PinIR): boolean {
  return symbol.pinNames?.hidden !== true && pin.hidden !== true && pin.name !== undefined && pin.name !== '' && pin.nameEffects?.hidden !== true;
}

function drawPinNoConnectMarker(stage: Container, point: KicadPoint, scale: number, color: number): void {
  const markerSize = PIN_NO_CONNECT_MARKER_HALF_SIZE_MM * scale;
  stage.addChild(new Graphics()
    .moveTo(point.x - markerSize, point.y - markerSize)
    .lineTo(point.x + markerSize, point.y + markerSize)
    .moveTo(point.x + markerSize, point.y - markerSize)
    .lineTo(point.x - markerSize, point.y + markerSize)
    .stroke(strokeStyle(color, strokeWidth(0, scale))));
}

export function drawSchematicProperty(
  stage: Container,
  property: PropertyIR,
  viewport: ReturnType<typeof createSchematicViewport>,
  rotationOffset = 0,
  value = property.value
): void {
  if (!property.at || property.hidden === true) {
    return;
  }
  const point = schematicPointToScreenPoint(property.at, viewport);
  const fontSize = kicadTextPx(property.effects?.font?.size?.y, viewport.scale);
  const rawRotation = property.at.rotation + rotationOffset;
  drawStrokeText(stage, {
    text: value,
    x: point.x,
    y: point.y,
    size: fontSize,
    color: LABEL_COLOR,
    anchor: { x: schematicTextAnchorX(property.effects?.justify, rawRotation), y: 0.5 },
    rotation: schematicTextRotationRadians(rawRotation),
    lineWidth: strokeTextWidth(viewport.scale)
  });
}
