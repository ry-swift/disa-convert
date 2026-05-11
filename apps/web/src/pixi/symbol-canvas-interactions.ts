import { Container, Graphics, Rectangle } from 'pixi.js';
import type { EditableSymbolElementRef, KicadGraphicItemAst, KicadPoint, PinIR, PropertyIR } from '@kicad-interop/sdk';
import { pinEndPoint, rectangleCorners } from '../renderers/symbol-layout.js';
import { measureStrokeText } from './newstroke-font.js';
import {
  normalizeScreenBounds,
  screenBoundsFromPoints,
  type PixiScreenBounds
} from './pixi-scene-utils.js';
import {
  SELECTED_COLOR,
  type InteractionHandlers,
  type RenderOptions,
  type SymbolTransform
} from './symbol-canvas-types.js';
import { kicadTextPx, propertyText, textSize } from './symbol-canvas-style.js';

export function registerGraphicInteraction(
  stage: Container,
  ref: EditableSymbolElementRef,
  graphic: KicadGraphicItemAst,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number,
  selectedElementId: string,
  handlers: InteractionHandlers,
  options: RenderOptions
): void {
  if (options.mode !== 'editor') {
    return;
  }

  const bounds = graphicScreenBounds(graphic, transform, scale);
  if (bounds) {
    addInteractionOverlay(stage, bounds, ref, ref.id === selectedElementId, handlers);
  }
}

export function registerPinInteraction(
  stage: Container,
  ref: EditableSymbolElementRef,
  pin: PinIR,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number,
  selectedElementId: string,
  handlers: InteractionHandlers,
  options: RenderOptions
): void {
  if (options.mode !== 'editor' || !pin.at || pin.length === undefined) {
    return;
  }

  const bounds = screenBoundsFromPoints([transform(pin.at), transform(pinEndPoint(pin.at, pin.length))], Math.max(8, 0.45 * scale));
  addInteractionOverlay(stage, bounds, ref, ref.id === selectedElementId, handlers);
}

export function registerLabelInteraction(
  stage: Container,
  ref: EditableSymbolElementRef,
  property: PropertyIR,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number,
  selectedElementId: string,
  handlers: InteractionHandlers,
  options: RenderOptions
): void {
  if (options.mode !== 'editor' || !property.at) {
    return;
  }

  const point = transform(property.at);
  const fontSize = textSize(property, scale);
  const bounds = textScreenBounds(propertyText(property, options), point, fontSize, Math.max(8, 0.25 * scale));
  addInteractionOverlay(stage, bounds, ref, ref.id === selectedElementId, handlers);
}

function addInteractionOverlay(
  stage: Container,
  bounds: PixiScreenBounds,
  ref: EditableSymbolElementRef,
  selected: boolean,
  handlers: InteractionHandlers
): void {
  const normalized = normalizeScreenBounds(bounds);
  const overlay = new Graphics()
    .rect(normalized.x, normalized.y, normalized.width, normalized.height)
    .fill({ color: SELECTED_COLOR, alpha: 0.001 });

  if (selected) {
    overlay
      .rect(normalized.x, normalized.y, normalized.width, normalized.height)
      .stroke({ color: SELECTED_COLOR, width: 2, alpha: 0.95 });
    const handle = Math.min(9, Math.max(5, Math.min(normalized.width, normalized.height) * 0.18));
    overlay
      .circle(normalized.x + normalized.width, normalized.y, handle)
      .fill({ color: SELECTED_COLOR, alpha: 0.95 });
  }

  overlay.eventMode = 'static';
  overlay.cursor = 'move';
  overlay.hitArea = new Rectangle(normalized.x, normalized.y, normalized.width, normalized.height);
  overlay.on('pointerdown', (event) => handlers.pointerDown(ref, event));
  stage.addChild(overlay);
}

function graphicScreenBounds(
  graphic: KicadGraphicItemAst,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number
): PixiScreenBounds | undefined {
  switch (graphic.kind) {
    case 'rectangle': {
      const rect = rectangleCorners(graphic);
      if (!rect) {
        return undefined;
      }
      return screenBoundsFromPoints([
        transform({ x: rect.x, y: rect.y }),
        transform({ x: rect.x + rect.width, y: rect.y + rect.height })
      ], Math.max(6, 0.25 * scale));
    }
    case 'polyline':
    case 'bezier':
      return screenBoundsFromPoints(graphic.points.map(transform), Math.max(6, 0.25 * scale));
    case 'circle':
      if (!graphic.center || graphic.radius === undefined) {
        return undefined;
      }
      {
        const center = transform(graphic.center);
        const radius = Math.max(graphic.radius * scale, 4);
        return { x: center.x - radius, y: center.y - radius, width: radius * 2, height: radius * 2 };
      }
    case 'arc':
      return screenBoundsFromPoints(
        [graphic.start, graphic.mid, graphic.end].filter((point): point is KicadPoint => Boolean(point)).map(transform),
        Math.max(6, 0.25 * scale)
      );
    case 'text':
      if (!graphic.at) {
        return undefined;
      }
      return textScreenBounds(
        graphic.value,
        transform(graphic.at),
        kicadTextPx(graphic.effects?.font?.size?.y, scale),
        Math.max(8, 0.25 * scale)
      );
  }
}

function textScreenBounds(text: string, point: { x: number; y: number }, fontSize: number, padding: number): PixiScreenBounds {
  const metrics = measureStrokeText(text, fontSize);
  return {
    x: point.x - metrics.width / 2 - padding,
    y: point.y - metrics.height / 2 - padding,
    width: metrics.width + padding * 2,
    height: metrics.height + padding * 2
  };
}
