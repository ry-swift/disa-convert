import { Application, Container, Graphics, Rectangle } from 'pixi.js';
import type { createSymbolLayout } from '../renderers/symbol-layout.js';
import { ensureStrokeGlyphCoverage } from '../renderers/newstroke-text.js';
import type { CanvasViewportState } from './canvas-viewport.js';
import {
  applyRelativeViewportTransform,
  cacheStableLayer,
  createPixiRenderGroup,
  destroyStageChildren
} from './pixi-scene-utils.js';
import { drawGraphic } from './symbol-canvas-graphic-drawing.js';
import { drawLabel, drawPin } from './symbol-canvas-pin-drawing.js';
import {
  electricalTypeLabel,
  propertyText
} from './symbol-canvas-style.js';
import {
  AXIS_COLOR,
  GRID_COLOR,
  type InteractionHandlers,
  type RenderOptions,
  type SymbolCanvasMode,
  type SymbolPixiRenderScene,
  type SymbolTransform
} from './symbol-canvas-types.js';
import {
  registerGraphicInteraction,
  registerLabelInteraction,
  registerPinInteraction
} from './symbol-canvas-interactions.js';

export function renderScene(
  app: Application,
  layout: ReturnType<typeof createSymbolLayout>,
  mode: SymbolCanvasMode,
  selectedElementId: string,
  viewport: CanvasViewportState,
  handlers: InteractionHandlers
): SymbolPixiRenderScene {
  destroyStageChildren(app.stage);

  const options = renderOptions(mode);
  const { root: world, gridLayer, contentLayer, controlsLayer } = createSymbolPixiRenderLayers();
  const width = app.screen.width;
  const height = app.screen.height;
  const scale = viewport.scale;
  const centerX = (layout.bounds.minX + layout.bounds.maxX) / 2;
  const centerY = (layout.bounds.minY + layout.bounds.maxY) / 2;
  const transform = (point: { x: number; y: number }) => ({
    x: width / 2 + (point.x - centerX) * scale + viewport.offsetX,
    y: height / 2 - (point.y - centerY) * scale + viewport.offsetY
  });

  app.stage.eventMode = 'static';
  app.stage.hitArea = new Rectangle(0, 0, width, height);
  world.eventMode = options.mode === 'editor' ? 'passive' : 'none';

  if (options.showGrid) {
    drawGrid(gridLayer, width, height, transform, scale);
  }
  for (const graphic of layout.graphics) {
    drawGraphic(contentLayer, graphic.graphic.ast, transform, scale);
  }
  if (options.showHiddenProperties) {
    for (const label of layout.labels.filter((item) => item.property.hidden)) {
      drawLabel(contentLayer, label.property, transform, scale, options);
    }
  }
  for (const pin of layout.pins) {
    drawPin(contentLayer, pin.pin, transform, scale, options);
  }
  for (const label of layout.labels.filter((item) => !item.property.hidden)) {
    drawLabel(contentLayer, label.property, transform, scale, options);
  }

  const scene = {
    root: world,
    gridLayer,
    contentLayer,
    controlsLayer,
    layout,
    options,
    builtViewport: viewport,
    screen: {
      width,
      height
    }
  };
  redrawSymbolControls(scene, selectedElementId, handlers);
  cacheStableLayer(gridLayer, options.showGrid);
  cacheStableLayer(contentLayer, true);
  app.stage.addChild(world);
  return scene;
}

function createSymbolPixiRenderLayers(): {
  readonly root: Container;
  readonly gridLayer: Container;
  readonly contentLayer: Container;
  readonly controlsLayer: Container;
} {
  const root = createPixiRenderGroup('symbol-world');
  const gridLayer = createPixiRenderGroup('symbol-grid-layer');
  const contentLayer = createPixiRenderGroup('symbol-content-layer');
  const controlsLayer = createPixiRenderGroup('symbol-controls-layer');

  root.addChild(gridLayer, contentLayer, controlsLayer);

  return {
    root,
    gridLayer,
    contentLayer,
    controlsLayer
  };
}

export function applySymbolSceneViewport(
  scene: SymbolPixiRenderScene,
  viewport: CanvasViewportState,
  screen: { readonly width: number; readonly height: number }
): void {
  applyRelativeViewportTransform(scene.root, viewport, scene.builtViewport, {
    x: screen.width / 2,
    y: screen.height / 2
  });
}

export function redrawSymbolControls(
  scene: SymbolPixiRenderScene,
  selectedElementId: string,
  handlers: InteractionHandlers
): void {
  const layout = scene.layout;
  const options = scene.options;
  const centerX = (layout.bounds.minX + layout.bounds.maxX) / 2;
  const centerY = (layout.bounds.minY + layout.bounds.maxY) / 2;
  scene.controlsLayer.removeChildren();

  const scale = scene.builtViewport.scale;
  const worldTransform = (point: { x: number; y: number }) => ({
    x: scene.screen.width / 2 + (point.x - centerX) * scale + scene.builtViewport.offsetX,
    y: scene.screen.height / 2 - (point.y - centerY) * scale + scene.builtViewport.offsetY
  });

  for (const graphic of layout.graphics) {
    registerGraphicInteraction(scene.controlsLayer, graphic.ref, graphic.graphic.ast, worldTransform, scale, selectedElementId, handlers, options);
  }
  if (options.showHiddenProperties) {
    for (const label of layout.labels.filter((item) => item.property.hidden)) {
      registerLabelInteraction(scene.controlsLayer, label.ref, label.property, worldTransform, scale, selectedElementId, handlers, options);
    }
  }
  for (const pin of layout.pins) {
    registerPinInteraction(scene.controlsLayer, pin.ref, pin.pin, worldTransform, scale, selectedElementId, handlers, options);
  }
  for (const label of layout.labels.filter((item) => !item.property.hidden)) {
    registerLabelInteraction(scene.controlsLayer, label.ref, label.property, worldTransform, scale, selectedElementId, handlers, options);
  }
}

export function renderOptions(mode: SymbolCanvasMode): RenderOptions {
  return {
    mode,
    showGrid: mode === 'editor',
    showHiddenProperties: false,
    showElectricalLabels: mode === 'editor',
    showPinEndpointCircles: mode === 'editor',
    hiddenPinsGrey: mode === 'editor',
    referenceSuffix: mode === 'kicad-svg'
  };
}

export async function ensureSymbolPixiGlyphCoverage(
  layout: ReturnType<typeof createSymbolLayout>,
  options: RenderOptions
): Promise<void> {
  const uniqueTexts = [...new Set(collectSymbolPixiStrokeTexts(layout, options).filter((text) => text.length > 0))];
  if (uniqueTexts.length === 0) {
    return;
  }

  await Promise.all(uniqueTexts.map((text) => ensureStrokeGlyphCoverage(text)));
}

function collectSymbolPixiStrokeTexts(
  layout: ReturnType<typeof createSymbolLayout>,
  options: RenderOptions
): readonly string[] {
  const texts: string[] = [];

  for (const graphic of layout.graphics) {
    const ast = graphic.graphic.ast;
    if (ast.kind === 'text' && ast.at && !ast.effects?.hidden) {
      texts.push(ast.value);
    }
  }

  for (const label of layout.labels) {
    if (!label.property.at || (!options.showHiddenProperties && label.property.hidden)) {
      continue;
    }
    texts.push(propertyText(label.property, options));
  }

  for (const item of layout.pins) {
    const pin = item.pin;
    if (!pin.at || pin.length === undefined) {
      continue;
    }
    if (pin.number) {
      texts.push(pin.number);
    }
    if (options.showElectricalLabels && !pin.hidden) {
      texts.push(electricalTypeLabel(pin.electricalType));
    }
  }

  return texts;
}

function drawGrid(
  stage: Container,
  width: number,
  height: number,
  transform: (point: { x: number; y: number }) => { x: number; y: number },
  scale: number
): void {
  const grid = new Graphics();
  const step = Math.max(8, 2.54 * scale);
  const origin = transform({ x: 0, y: 0 });
  const overscan = Math.max(width, height);
  const minX = -overscan;
  const minY = -overscan;
  const maxX = width + overscan;
  const maxY = height + overscan;
  const startX = minX + positiveModulo(origin.x - minX, step);
  const startY = minY + positiveModulo(origin.y - minY, step);
  for (let x = startX; x <= maxX; x += step) {
    for (let y = startY; y <= maxY; y += step) {
      grid.circle(x, y, 1).fill({ color: GRID_COLOR, alpha: 0.55 });
    }
  }
  grid.moveTo(origin.x, minY).lineTo(origin.x, maxY).moveTo(minX, origin.y).lineTo(maxX, origin.y);
  grid.stroke({ color: AXIS_COLOR, width: 1.5, alpha: 0.85 });
  stage.addChild(grid);
}

function positiveModulo(value: number, divisor: number): number {
  return ((value % divisor) + divisor) % divisor;
}
