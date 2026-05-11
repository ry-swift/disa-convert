import { Application, Container, Graphics, Rectangle, type FederatedPointerEvent } from 'pixi.js';
import type { EditableSchematicElementRef } from '@kicad-interop/sdk';
import type { SchematicRenderLayout } from '../renderers/schematic-layout.js';
import { createSchematicViewport, schematicPointToScreenPoint } from '../renderers/schematic-layout.js';
import type { SchematicViewportState } from './schematic-viewport.js';
import {
  applyRelativeViewportTransform,
  createPixiRenderGroup,
  destroyStageChildren,
  type PixiScreenBounds
} from './pixi-scene-utils.js';
import { drawStrokeText } from './newstroke-font.js';
import { visibleSchematicPropertyValue } from '../renderers/schematic-symbol-display.js';
import { colorFromKiCad, createRoundedStrokeStyle as strokeStyle } from './pixi-drawing-utils.js';
import { drawPage, type PageRenderOptions } from './schematic-canvas-page.js';
import { drawMissingSymbol, drawSchematicProperty, drawSymbolInstance } from './schematic-canvas-symbol-drawing.js';
import {
  addSelectionOverlay,
  drawPolyline,
  editableSchematicRef
} from './schematic-canvas-connectivity.js';
import {
  CANVAS_BACKGROUND,
  DEFAULT_BUS_WIDTH_MM,
  DEFAULT_JUNCTION_DIAMETER_MM,
  DEFAULT_MARKER_SIZE_MM,
  DEFAULT_WIRE_WIDTH_MM,
  LABEL_COLOR,
  PIN_TEXT_COLOR,
  SHEET_FILL,
  type SchematicElementSelectEvent,
  SYMBOL_COLOR,
  WIRE_COLOR,
  type SchematicCanvasMode,
  type SchematicControlOverlay,
  type SchematicPixiRenderLayers,
  type SchematicPixiRenderScene
} from './schematic-canvas-types.js';
import { junctionRadiusPx, kicadTextPx, strokeTextWidth, strokeWidth } from './schematic-canvas-style.js';

export function renderScene(
  app: Application,
  layout: SchematicRenderLayout,
  state: SchematicViewportState,
  pageOptions: PageRenderOptions,
  mode: SchematicCanvasMode,
  selectedElementId: string,
  hoveredElementId: string,
  events: {
    readonly select: (event: SchematicElementSelectEvent) => void;
    readonly beginDrag: (ref: EditableSchematicElementRef, event: FederatedPointerEvent) => void;
    readonly hover: (id: string) => void;
  }
): SchematicPixiRenderScene {
  destroyStageChildren(app.stage);
  app.stage.hitArea = new Rectangle(0, 0, app.screen.width, app.screen.height);
  const controlOverlays: SchematicControlOverlay[] = [];

  const viewport = createSchematicViewport(layout.bounds, {
    widthPx: app.screen.width,
    heightPx: app.screen.height,
    scale: state.scale,
    offsetX: state.offsetX,
    offsetY: state.offsetY
  });
  const { root: world, staticLayer, connectivityLayer, controlsLayer } = createSchematicPixiRenderLayers();

  drawPage(staticLayer, layout, viewport, pageOptions);

  for (const wire of layout.wires) {
    addControlOverlay(controlOverlays, wire.id, 'wire', drawPolyline(connectivityLayer, wire.points, wire.item.stroke, viewport, 'wire'));
  }
  for (const bus of layout.buses) {
    addControlOverlay(controlOverlays, bus.id, 'bus', drawPolyline(connectivityLayer, bus.points, bus.item.stroke, viewport, 'bus'));
  }
  for (const busEntry of layout.busEntries) {
    if (busEntry.at && 'size' in busEntry.item && busEntry.item.size) {
      addControlOverlay(controlOverlays, busEntry.id, 'bus-entry', drawPolyline(
        connectivityLayer,
        [busEntry.at, { x: busEntry.at.x + busEntry.item.size.x, y: busEntry.at.y + busEntry.item.size.y }],
        'stroke' in busEntry.item ? busEntry.item.stroke : undefined,
        viewport,
        'bus'
      ));
    }
  }
  for (const junction of layout.junctions) {
    if (junction.at) {
      const point = schematicPointToScreenPoint(junction.at, viewport);
      const radius = junctionRadiusPx('diameter' in junction.item ? junction.item.diameter : undefined, viewport.scale);
      const graphic = new Graphics().circle(point.x, point.y, radius).fill(WIRE_COLOR);
      connectivityLayer.addChild(graphic);
      controlOverlays.push({
        id: junction.id,
        kind: 'junction',
        bounds: { x: point.x - radius, y: point.y - radius, width: radius * 2, height: radius * 2 }
      });
    }
  }
  for (const noConnect of layout.noConnects) {
    if (noConnect.at) {
      const point = schematicPointToScreenPoint(noConnect.at, viewport);
      const markerSize = (DEFAULT_MARKER_SIZE_MM / 2) * viewport.scale;
      const graphic = new Graphics()
        .moveTo(point.x - markerSize, point.y - markerSize)
        .lineTo(point.x + markerSize, point.y + markerSize)
        .moveTo(point.x + markerSize, point.y - markerSize)
        .lineTo(point.x - markerSize, point.y + markerSize)
        .stroke(strokeStyle(WIRE_COLOR, DEFAULT_WIRE_WIDTH_MM * viewport.scale));
      connectivityLayer.addChild(graphic);
      controlOverlays.push({
        id: noConnect.id,
        kind: 'no-connect',
        bounds: { x: point.x - markerSize, y: point.y - markerSize, width: markerSize * 2, height: markerSize * 2 }
      });
    }
  }
  for (const sheet of layout.sheets) {
    if (sheet.at && sheet.size) {
      const topLeft = schematicPointToScreenPoint(sheet.at, viewport);
      const width = Math.max(sheet.size.x, 0) * viewport.scale;
      const height = Math.max(sheet.size.y, 0) * viewport.scale;
      const graphic = new Graphics()
        .rect(topLeft.x, topLeft.y, width, height)
        .fill({ color: SHEET_FILL, alpha: 0.35 })
        .stroke(strokeStyle(
          colorFromKiCad(sheet.item.stroke?.color, SYMBOL_COLOR),
          strokeWidth(sheet.item.stroke?.width, viewport.scale)
        ));
      connectivityLayer.addChild(graphic);
      controlOverlays.push({
        id: sheet.id,
        kind: 'sheet',
        bounds: { x: topLeft.x, y: topLeft.y, width, height }
      });
    }
  }
  for (const symbol of layout.symbols) {
    if (symbol.instance.at) {
      const point = schematicPointToScreenPoint(symbol.instance.at, viewport);
      const bounds = symbol.symbol
        ? drawSymbolInstance(staticLayer, symbol.symbol, symbol.units, symbol.instance.at, viewport)
        : drawMissingSymbol(staticLayer, point);
      for (const property of symbol.instance.properties) {
        drawSchematicProperty(
          staticLayer,
          property,
          viewport,
          symbol.instance.at.rotation,
          visibleSchematicPropertyValue(property, symbol.instance, symbol.symbol)
        );
      }
      controlOverlays.push({
        id: symbol.id,
        kind: 'symbol-instance',
        bounds
      });
    }
  }
  for (const label of [...layout.labels, ...layout.globalLabels, ...layout.hierarchicalLabels]) {
    if (label.at) {
      const point = schematicPointToScreenPoint(label.at, viewport);
      drawStrokeText(connectivityLayer, {
        text: label.text,
        x: point.x,
        y: point.y,
        size: kicadTextPx(label.item.effects?.font?.size?.y, viewport.scale),
        color: LABEL_COLOR,
        lineWidth: strokeTextWidth(viewport.scale)
      });
    }
  }

  const scene = {
    root: world,
    staticLayer,
    connectivityLayer,
    controlsLayer,
    layout,
    controlOverlays,
    builtViewportState: state
  };
  redrawSchematicControls(scene, mode, selectedElementId, hoveredElementId, events);
  app.stage.addChild(world);
  return scene;
}

export function createSchematicPixiRenderLayers(): SchematicPixiRenderLayers {
  const root = createPixiRenderGroup('schematic-world');
  const staticLayer = createPixiRenderGroup('schematic-static-layer');
  const connectivityLayer = createPixiRenderGroup('schematic-connectivity-layer');
  const controlsLayer = createPixiRenderGroup('schematic-controls-layer');

  root.addChild(staticLayer, connectivityLayer, controlsLayer);

  return {
    root,
    staticLayer,
    connectivityLayer,
    controlsLayer
  };
}

export function addControlOverlay(
  overlays: SchematicControlOverlay[],
  id: string,
  kind: string,
  bounds: PixiScreenBounds | undefined
): void {
  if (!bounds) {
    return;
  }
  overlays.push({ id, kind, bounds });
}

export function applySchematicSceneViewport(
  scene: SchematicPixiRenderScene,
  viewport: SchematicViewportState
): void {
  applyRelativeViewportTransform(scene.root, viewport, scene.builtViewportState);
}

export function redrawSchematicControls(
  scene: SchematicPixiRenderScene,
  mode: SchematicCanvasMode,
  selectedElementId: string,
  hoveredElementId: string,
  events: {
    readonly select: (event: SchematicElementSelectEvent) => void;
    readonly beginDrag: (ref: EditableSchematicElementRef, event: FederatedPointerEvent) => void;
    readonly hover: (id: string) => void;
  }
): void {
  scene.controlsLayer.removeChildren();
  for (const overlay of scene.controlOverlays) {
    addSelectionOverlay(
      scene.controlsLayer,
      overlay.id,
      overlay.kind,
      overlay.bounds.x,
      overlay.bounds.y,
      overlay.bounds.width,
      overlay.bounds.height,
      mode,
      selectedElementId,
      hoveredElementId,
      events
    );
  }
}
