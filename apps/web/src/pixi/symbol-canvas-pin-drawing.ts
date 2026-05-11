import { Container, Graphics } from 'pixi.js';
import type { PinIR, PropertyIR } from '@kicad-interop/sdk';
import { pinEndPoint, pinNumberPlacement } from '../renderers/symbol-layout.js';
import { drawStrokeText } from './newstroke-font.js';
import { createRoundedStrokeStyle as strokeStyle } from './pixi-drawing-utils.js';
import {
  CANVAS_BACKGROUND,
  HIDDEN_GREY,
  KICAD_GREEN,
  KICAD_PIN_TEXT,
  KICAD_RED,
  type RenderOptions,
  type SymbolTransform
} from './symbol-canvas-types.js';
import {
  electricalTypeLabel,
  propertyText,
  strokeTextWidth,
  strokeWidth,
  textSize,
  kicadTextPx
} from './symbol-canvas-style.js';

export function drawPin(
  stage: Container,
  pin: PinIR,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number,
  options: RenderOptions
): void {
  if (!pin.at || pin.length === undefined) {
    return;
  }

  const start = transform(pin.at);
  const end = transform(pinEndPoint(pin.at, pin.length));
  const pinColor = options.hiddenPinsGrey && pin.hidden ? HIDDEN_GREY : KICAD_RED;
  const pinAlpha = options.hiddenPinsGrey && pin.hidden ? 0.72 : 1;
  const line = new Graphics()
    .moveTo(start.x, start.y)
    .lineTo(end.x, end.y)
    .stroke(strokeStyle(pinColor, strokeWidth(0, scale), pinAlpha));
  stage.addChild(line);

  if (pin.electricalType === 'no_connect') {
    drawNoConnectMarker(stage, start, scale, pinColor, pinAlpha);
  } else if (options.showPinEndpointCircles && !pin.hidden) {
    const endpoint = new Graphics()
      .circle(start.x, start.y, Math.max(5, 0.254 * scale))
      .fill({ color: CANVAS_BACKGROUND, alpha: 1 })
      .stroke(strokeStyle(KICAD_RED, strokeWidth(0, scale)));
    stage.addChild(endpoint);
  }

  drawPinNumber(stage, pin, start, end, scale, options);
  if (options.showElectricalLabels) {
    drawPinTypeLabel(stage, pin, start, scale);
  }
}

function drawNoConnectMarker(stage: Container, point: { x: number; y: number }, scale: number, color: number, alpha: number): void {
  const markerSize = Math.max(8, Math.min(20, 0.381 * scale));
  const marker = new Graphics()
    .moveTo(point.x - markerSize, point.y - markerSize)
    .lineTo(point.x + markerSize, point.y + markerSize)
    .moveTo(point.x + markerSize, point.y - markerSize)
    .lineTo(point.x - markerSize, point.y + markerSize)
    .stroke(strokeStyle(color, strokeWidth(0, scale), alpha));
  stage.addChild(marker);
}

function drawPinNumber(
  stage: Container,
  pin: PinIR,
  start: { x: number; y: number },
  end: { x: number; y: number },
  scale: number,
  options: RenderOptions
): void {
  if (!pin.number) {
    return;
  }

  const textColor = options.hiddenPinsGrey && pin.hidden ? HIDDEN_GREY : KICAD_PIN_TEXT;
  const fontSize = kicadTextPx(pin.numberEffects?.font?.size?.y, scale);
  const alpha = options.hiddenPinsGrey && pin.hidden ? 0.78 : 1;
  const placement = pinNumberPlacement(start, end, scale, pin.numberEffects?.font?.size?.y);
  drawStrokeText(stage, {
    text: pin.number,
    x: placement.x,
    y: placement.y,
    size: fontSize,
    color: textColor,
    alpha,
    anchor: placement.anchor,
    rotation: (placement.rotation * Math.PI) / 180,
    lineWidth: strokeTextWidth(fontSize, scale)
  });
}

function drawPinTypeLabel(stage: Container, pin: PinIR, start: { x: number; y: number }, scale: number): void {
  if (pin.hidden) {
    return;
  }

  const leftFacing = pin.at?.rotation === 180;
  const value = electricalTypeLabel(pin.electricalType);
  const fontSize = kicadTextPx(pin.nameEffects?.font?.size?.y, scale);
  const x = leftFacing ? start.x + 0.635 * scale : start.x - 0.635 * scale;

  drawStrokeText(stage, {
    text: value,
    x,
    y: start.y,
    size: fontSize,
    color: 0x3f50ff,
    anchor: { x: leftFacing ? 0 : 1, y: 0.5 },
    lineWidth: strokeTextWidth(fontSize, scale)
  });
}

export function drawLabel(
  stage: Container,
  property: PropertyIR,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number,
  options: RenderOptions
): void {
  if (!property.at) {
    return;
  }

  const point = transform(property.at);
  const hidden = property.hidden === true;
  const value = propertyText(property, options);
  const fontSize = textSize(property, scale);
  const color = hidden ? HIDDEN_GREY : KICAD_GREEN;
  const alpha = hidden ? 0.72 : 1;

  drawStrokeText(stage, {
    text: value,
    x: point.x,
    y: point.y,
    size: fontSize,
    color,
    alpha,
    anchor: { x: 0.5, y: 0.5 },
    rotation: (-property.at.rotation * Math.PI) / 180,
    lineWidth: strokeTextWidth(fontSize, scale)
  });
}
