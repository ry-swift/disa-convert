import { Container, Graphics } from 'pixi.js';
import type { KicadGraphicItemAst, KicadPoint } from '@kicad-interop/sdk';
import { rectangleCorners } from '../renderers/symbol-layout.js';
import { drawStrokeText } from './newstroke-font.js';
import {
  angleBetweenCounterclockwise,
  circleFromThreePoints,
  createRoundedStrokeStyle as strokeStyle
} from './pixi-drawing-utils.js';
import { KICAD_GREEN, KICAD_RED, type SymbolTransform } from './symbol-canvas-types.js';
import {
  fillStyle,
  kicadTextPx,
  strokeColor,
  strokeTextWidth,
  strokeWidth
} from './symbol-canvas-style.js';

export function drawGraphic(
  stage: Container,
  graphic: KicadGraphicItemAst,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number
): void {
  const color = strokeColor(graphic);
  switch (graphic.kind) {
    case 'rectangle':
      drawRectangle(stage, graphic, transform, scale);
      break;
    case 'polyline':
      drawPolyline(stage, graphic.points, transform, strokeWidth(graphic.stroke?.width, scale), graphic.fill?.type === 'outline', color);
      break;
    case 'bezier':
      drawBezier(stage, graphic.points, transform, strokeWidth(graphic.stroke?.width, scale), graphic.fill?.type === 'outline', color);
      break;
    case 'circle':
      if (graphic.center && graphic.radius !== undefined) {
        const center = transform(graphic.center);
        const circle = new Graphics()
          .circle(center.x, center.y, Math.max(graphic.radius * scale, 0.5))
          .fill(fillStyle(graphic.fill?.type, graphic.fill?.color))
          .stroke(strokeStyle(color, strokeWidth(graphic.stroke?.width, scale)));
        stage.addChild(circle);
      }
      break;
    case 'arc':
      drawArc(stage, graphic, transform, strokeWidth(graphic.stroke?.width, scale), color);
      break;
    case 'text':
      drawGraphicText(stage, graphic, transform, scale);
      break;
  }
}

function drawRectangle(
  stage: Container,
  graphic: Extract<KicadGraphicItemAst, { kind: 'rectangle' }>,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number
): void {
  const rect = rectangleCorners(graphic);
  if (!rect) {
    return;
  }

  const start = transform({ x: rect.x, y: rect.y + rect.height });
  const width = rect.width * scale;
  const height = rect.height * scale;
  const lineWidth = strokeWidth(graphic.stroke?.width, scale);
  const color = strokeColor(graphic);
  const shape = new Graphics();

  if (width < 1 || height < 1) {
    const end = transform({ x: rect.x + rect.width, y: rect.y });
    shape.moveTo(start.x, start.y).lineTo(end.x, end.y).stroke(strokeStyle(color, lineWidth));
  } else {
    shape
      .rect(start.x, start.y, width, height)
      .fill(fillStyle(graphic.fill?.type, graphic.fill?.color))
      .stroke(strokeStyle(color, lineWidth));
  }

  stage.addChild(shape);
}

function drawPolyline(
  stage: Container,
  points: readonly { x: number; y: number }[],
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  width: number,
  closedFill: boolean,
  color = KICAD_RED
): void {
  if (points.length < 2) {
    return;
  }

  const line = new Graphics();
  const [first, ...rest] = points;
  if (!first) {
    return;
  }
  const start = transform(first);
  line.moveTo(start.x, start.y);
  for (const point of rest) {
    const next = transform(point);
    line.lineTo(next.x, next.y);
  }
  if (closedFill && points.length >= 3) {
    line.closePath();
    line.fill({ color, alpha: 1 });
  }
  line.stroke(strokeStyle(color, width));
  stage.addChild(line);
}

function drawBezier(
  stage: Container,
  points: readonly KicadPoint[],
  transform: (point: KicadPoint) => { x: number; y: number },
  width: number,
  closedFill: boolean,
  color = KICAD_RED
): void {
  if (points.length < 4) {
    drawPolyline(stage, points, transform, width, closedFill, color);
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
    curve.closePath();
    curve.fill({ color, alpha: 1 });
  }
  curve.stroke(strokeStyle(color, width));
  stage.addChild(curve);
}

function drawArc(
  stage: Container,
  graphic: Extract<KicadGraphicItemAst, { kind: 'arc' }>,
  transform: (point: KicadPoint) => { x: number; y: number },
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
    drawPolyline(stage, [graphic.start, graphic.mid, graphic.end], transform, width, false, color);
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

function drawGraphicText(
  stage: Container,
  graphic: Extract<KicadGraphicItemAst, { kind: 'text' }>,
  transform: (point: KicadPoint) => { x: number; y: number },
  scale: number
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
    color: KICAD_GREEN,
    anchor: { x: 0.5, y: 0.5 },
    rotation: (-graphic.at.rotation * Math.PI) / 180,
    lineWidth: strokeTextWidth(fontSize, scale)
  });
}
