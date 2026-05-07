import { Application, Container, Graphics, Rectangle, type FederatedPointerEvent } from 'pixi.js';
import { defineComponent, h, onBeforeUnmount, onMounted, ref, watch, type PropType } from 'vue';
import type { KicadAt, KicadGraphicItemAst, KicadPoint, PinIR, PropertyIR, SchematicIR, StrokeStyle, SymbolIR, SymbolUnitIR } from '../../kicad/index.js';
import { DEFAULT_PIN_NAME_OFFSET_MM, pinEndPoint, pinNamePlacement, pinNumberPlacement, rectangleCorners } from '../render/symbol-layout.js';
import {
  createSchematicLayout,
  createSchematicViewport,
  schematicPointToScreenPoint,
  transformSchematicLocalPoint,
  type SchematicRenderLayout
} from '../render/schematic-layout.js';
import {
  createInitialSchematicViewport,
  panSchematicViewport,
  zoomSchematicViewport,
  type SchematicViewportState
} from './schematic-viewport.js';
import { drawStrokeText, kicadStrokeTextSizeMm } from './newstroke-font.js';

const CANVAS_BACKGROUND = '#f4f3ed';
const WIRE_COLOR = 0x009600;
const GRID_COLOR = 0xc8c8c8;
const SYMBOL_COLOR = 0x840000;
const LABEL_COLOR = 0x006464;
const SHEET_FILL = 0xffffc2;
const BODY_FILL = 0xffffc2;
const PIN_TEXT_COLOR = 0xa90000;
const TWO_PI = Math.PI * 2;
const DEFAULT_WIRE_WIDTH_MM = 0.1524;
const DEFAULT_BUS_WIDTH_MM = 0.3048;
const DEFAULT_TEXT_SIZE_MM = 1.27;
const DEFAULT_MARKER_SIZE_MM = 1.27;
const DEFAULT_JUNCTION_DIAMETER_MM = 0.9144;
const DEFAULT_WORKSHEET_STROKE_WIDTH_MM = 0.18;
const WORKSHEET_TEXT_FONT_SCALE = 0.75;
const PIN_NO_CONNECT_MARKER_HALF_SIZE_MM = 0.762;

export interface SchematicElementSelectEvent {
  readonly id: string;
  readonly kind: string;
}

export const SchematicCanvas = defineComponent({
  name: 'SchematicCanvas',
  props: {
    ir: {
      type: Object as PropType<SchematicIR>,
      required: true
    },
    selectedElementId: {
      type: String,
      default: ''
    },
    mode: {
      type: String as PropType<'viewer'>,
      default: 'viewer'
    },
    fileName: {
      type: String,
      default: 'MY-STM32.kicad_sch'
    },
    kicadVersion: {
      type: String,
      default: ''
    },
    sheetPath: {
      type: String,
      default: '/'
    }
  },
  emits: {
    'select-element': (_event: SchematicElementSelectEvent) => true
  },
  setup(props, { emit }) {
    const host = ref<HTMLDivElement | null>(null);
    let app: Application | undefined;
    let resizeObserver: ResizeObserver | undefined;
    let viewportState: SchematicViewportState | undefined;
    let lastDragPoint: KicadPoint | undefined;
    let hoveredElementId = '';
    let wheelTarget: HTMLDivElement | undefined;
    let wheelHandler: ((event: WheelEvent) => void) | undefined;

    const render = () => {
      if (!app) {
        return;
      }
      const layout = createSchematicLayout(props.ir);
      if (!viewportState) {
        viewportState = createInitialSchematicViewport(layout.bounds, app.screen);
      }
      renderScene(
        app,
        layout,
        viewportState,
        {
          fileName: props.fileName,
          kicadVersion: props.kicadVersion,
          sheetPath: props.sheetPath
        },
        props.selectedElementId,
        hoveredElementId,
        {
          select: (event) => emit('select-element', event),
          hover: (id) => {
            hoveredElementId = id;
            render();
          }
        }
      );
    };

    onMounted(async () => {
      if (!host.value) {
        return;
      }

      app = new Application();
      await app.init({
        antialias: true,
        autoDensity: true,
        background: CANVAS_BACKGROUND,
        resolution: window.devicePixelRatio || 1,
        resizeTo: host.value
      });

      wheelHandler = (event: WheelEvent) => {
        if (!viewportState) {
          return;
        }
        event.preventDefault();
        const rect = host.value?.getBoundingClientRect();
        const anchor = rect
          ? { x: event.clientX - rect.left, y: event.clientY - rect.top }
          : { x: 0, y: 0 };
        viewportState = zoomSchematicViewport(
          viewportState,
          anchor,
          event.deltaY < 0 ? 1.1 : 0.9
        );
        render();
      };
      wheelTarget = host.value;

      host.value.appendChild(app.canvas);
      wheelTarget.addEventListener('wheel', wheelHandler, { passive: false });

      app.stage.eventMode = 'static';
      app.stage.hitArea = new Rectangle(0, 0, app.screen.width, app.screen.height);
      app.stage.on('pointerdown', (event: FederatedPointerEvent) => {
        lastDragPoint = { x: event.global.x, y: event.global.y };
      });
      app.stage.on('globalpointermove', (event: FederatedPointerEvent) => {
        if (!lastDragPoint || !viewportState) {
          return;
        }
        const next = { x: event.global.x, y: event.global.y };
        viewportState = panSchematicViewport(viewportState, {
          x: next.x - lastDragPoint.x,
          y: next.y - lastDragPoint.y
        });
        lastDragPoint = next;
        render();
      });
      app.stage.on('pointerup', () => {
        lastDragPoint = undefined;
      });
      app.stage.on('pointerupoutside', () => {
        lastDragPoint = undefined;
      });

      render();
      resizeObserver = new ResizeObserver(() => {
        if (app) {
          viewportState = createInitialSchematicViewport(createSchematicLayout(props.ir).bounds, app.screen);
          render();
        }
      });
      resizeObserver.observe(host.value);
    });

    watch(
      () => [props.ir, props.selectedElementId, props.fileName, props.kicadVersion, props.sheetPath] as const,
      () => render()
    );

    onBeforeUnmount(() => {
      resizeObserver?.disconnect();
      if (wheelTarget && wheelHandler) {
        wheelTarget.removeEventListener('wheel', wheelHandler);
      }
      app?.destroy({ removeView: true }, { children: true, texture: true, textureSource: true });
      app = undefined;
    });

    return () => h('div', { ref: host, class: 'schematic-canvas', 'aria-label': 'PixiJS KiCad schematic preview' });
  }
});

function renderScene(
  app: Application,
  layout: SchematicRenderLayout,
  state: SchematicViewportState,
  pageOptions: PageRenderOptions,
  selectedElementId: string,
  hoveredElementId: string,
  events: {
    readonly select: (event: SchematicElementSelectEvent) => void;
    readonly hover: (id: string) => void;
  }
): void {
  app.stage.removeChildren();
  app.stage.hitArea = new Rectangle(0, 0, app.screen.width, app.screen.height);

  const viewport = createSchematicViewport(layout.bounds, {
    widthPx: app.screen.width,
    heightPx: app.screen.height,
    scale: state.scale,
    offsetX: state.offsetX,
    offsetY: state.offsetY
  });
  const world = new Container();

  drawPage(world, layout, viewport, pageOptions);

  for (const wire of layout.wires) {
    drawPolyline(world, wire.id, 'wire', wire.points, wire.item.stroke, viewport, selectedElementId, hoveredElementId, events);
  }
  for (const bus of layout.buses) {
    drawPolyline(world, bus.id, 'bus', bus.points, bus.item.stroke, viewport, selectedElementId, hoveredElementId, events);
  }
  for (const busEntry of layout.busEntries) {
    if (busEntry.at && 'size' in busEntry.item && busEntry.item.size) {
      drawPolyline(
        world,
        busEntry.id,
        'bus',
        [busEntry.at, { x: busEntry.at.x + busEntry.item.size.x, y: busEntry.at.y + busEntry.item.size.y }],
        'stroke' in busEntry.item ? busEntry.item.stroke : undefined,
        viewport,
        selectedElementId,
        hoveredElementId,
        events
      );
    }
  }
  for (const junction of layout.junctions) {
    if (junction.at) {
      const point = schematicPointToScreenPoint(junction.at, viewport);
      const radius = junctionRadiusPx('diameter' in junction.item ? junction.item.diameter : undefined, viewport.scale);
      const graphic = new Graphics().circle(point.x, point.y, radius).fill(WIRE_COLOR);
      world.addChild(graphic);
      addSelectionOverlay(world, junction.id, 'junction', point.x - radius, point.y - radius, radius * 2, radius * 2, selectedElementId, hoveredElementId, events);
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
      world.addChild(graphic);
      addSelectionOverlay(world, noConnect.id, 'no-connect', point.x - markerSize, point.y - markerSize, markerSize * 2, markerSize * 2, selectedElementId, hoveredElementId, events);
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
      world.addChild(graphic);
      addSelectionOverlay(world, sheet.id, 'sheet', topLeft.x, topLeft.y, width, height, selectedElementId, hoveredElementId, events);
    }
  }
  for (const symbol of layout.symbols) {
    if (symbol.instance.at) {
      const point = schematicPointToScreenPoint(symbol.instance.at, viewport);
      const bounds = symbol.symbol
        ? drawSymbolInstance(world, symbol.symbol, symbol.units, symbol.instance.at, viewport)
        : drawMissingSymbol(world, point);
      for (const property of symbol.instance.properties) {
        drawSchematicProperty(world, property, viewport, symbol.instance.at.rotation);
      }
      addSelectionOverlay(
        world,
        symbol.id,
        'symbol-instance',
        bounds.x,
        bounds.y,
        bounds.width,
        bounds.height,
        selectedElementId,
        hoveredElementId,
        events
      );
    }
  }
  for (const label of [...layout.labels, ...layout.globalLabels, ...layout.hierarchicalLabels]) {
    if (label.at) {
      const point = schematicPointToScreenPoint(label.at, viewport);
      drawStrokeText(world, {
        text: label.text,
        x: point.x,
        y: point.y,
        size: kicadTextPx(label.item.effects?.font?.size?.y, viewport.scale),
        color: LABEL_COLOR,
        lineWidth: strokeTextWidth(viewport.scale)
      });
    }
  }

  app.stage.addChild(world);
}

interface PageRenderOptions {
  readonly fileName: string;
  readonly kicadVersion: string;
  readonly sheetPath: string;
}

interface ScreenBounds {
  readonly x: number;
  readonly y: number;
  readonly width: number;
  readonly height: number;
}

function drawPage(
  stage: Container,
  layout: SchematicRenderLayout,
  viewport: ReturnType<typeof createSchematicViewport>,
  options: PageRenderOptions
): void {
  if (!layout.page) {
    return;
  }
  drawPageGrid(stage, layout.page, viewport);
  drawPageWorksheet(stage, layout.page, viewport, options);
}

function drawPageGrid(
  stage: Container,
  page: NonNullable<SchematicRenderLayout['page']>,
  viewport: ReturnType<typeof createSchematicViewport>
): void {
  const step = 12.7;
  const dots = new Graphics();
  for (let x = step; x < page.width; x += step) {
    for (let y = step; y < page.height; y += step) {
      const point = schematicPointToScreenPoint({ x, y }, viewport);
      dots.circle(point.x, point.y, viewport.scale * 0.12).fill({ color: GRID_COLOR, alpha: 0.55 });
    }
  }
  stage.addChild(dots);
}

function drawPageWorksheet(
  stage: Container,
  page: NonNullable<SchematicRenderLayout['page']>,
  viewport: ReturnType<typeof createSchematicViewport>,
  options: PageRenderOptions
): void {
  const margin = 10;
  const left = margin;
  const top = margin;
  const right = page.width - margin;
  const bottom = page.height - margin;
  const lineWidth = DEFAULT_WORKSHEET_STROKE_WIDTH_MM * viewport.scale;
  const worksheet = new Graphics();

  drawPageRect(worksheet, viewport, left, top, right - left, bottom - top, lineWidth);
  drawPageRect(worksheet, viewport, left + 2, top + 2, right - left - 4, bottom - top - 4, lineWidth);

  const innerLeft = left + 2;
  const innerRight = right - 2;
  const innerTop = top + 2;
  const innerBottom = bottom - 2;
  const zoneSize = 50;
  const columnCount = Math.max(1, Math.ceil((right - left) / zoneSize));
  const rowCount = Math.max(1, Math.ceil((bottom - top) / zoneSize));
  for (let index = 1; index < columnCount; index += 1) {
    const x = left + zoneSize * index;
    drawPageLine(worksheet, viewport, { x, y: top }, { x, y: innerTop }, lineWidth);
    drawPageLine(worksheet, viewport, { x, y: innerBottom }, { x, y: bottom }, lineWidth);
  }
  for (let index = 1; index < rowCount; index += 1) {
    const y = top + zoneSize * index;
    drawPageLine(worksheet, viewport, { x: left, y }, { x: innerLeft, y }, lineWidth);
    drawPageLine(worksheet, viewport, { x: innerRight, y }, { x: right, y }, lineWidth);
  }
  stage.addChild(worksheet);

  for (let index = 0; index < columnCount; index += 1) {
    const x = index === columnCount - 1 ? right - 2 : left + 25 + zoneSize * index;
    drawWorksheetText(stage, String(index + 1), { x, y: top + 1.65 }, viewport, 1.7333, { x: 0, y: 0 });
    drawWorksheetText(stage, String(index + 1), { x, y: bottom - 0.35 }, viewport, 1.7333, { x: 0, y: 0 });
  }
  for (let index = 0; index < rowCount; index += 1) {
    const y = top + 25 + zoneSize * index + 0.65;
    const label = String.fromCharCode(65 + index);
    drawWorksheetText(stage, label, { x: left + 1, y }, viewport, 1.7333);
    drawWorksheetText(stage, label, { x: right - 1, y }, viewport, 1.7333);
  }
  drawTitleBlock(stage, page, viewport, options, lineWidth);
}

function drawTitleBlock(
  stage: Container,
  page: NonNullable<SchematicRenderLayout['page']>,
  viewport: ReturnType<typeof createSchematicViewport>,
  options: PageRenderOptions,
  lineWidth: number
): void {
  const right = page.width - 12;
  const bottom = page.height - 12;
  const left = page.width - 120;
  const top = bottom - 32;
  const sheetY = top + 17.75;
  const fileY = top + 20.45;
  const titleY = top + 24.3;
  const metaY = bottom - 4.15;
  const footerY = bottom - 1.35;
  const block = new Graphics();

  drawPageRect(block, viewport, left, top, right - left, bottom - top, lineWidth);
  for (const y of [top + 15.5, top + 21.5, top + 25.5, top + 28.5]) {
    drawPageLine(block, viewport, { x: left, y }, { x: right, y }, lineWidth);
  }
  drawPageLine(block, viewport, { x: left + 20, y: bottom - 6.5 }, { x: left + 20, y: bottom - 3.5 }, lineWidth);
  drawPageLine(block, viewport, { x: right - 24, y: bottom - 6.5 }, { x: right - 24, y: bottom }, lineWidth);
  stage.addChild(block);

  drawWorksheetText(stage, `Sheet: ${options.sheetPath}`, { x: left + 1, y: sheetY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, `File: ${options.fileName}`, { x: left + 1, y: fileY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Title:', { x: left + 1, y: titleY }, viewport, 2.6666, { x: 0, y: 0 }, 0.4);
  drawWorksheetText(stage, `Size: ${page.name}`, { x: left + 1, y: metaY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Date:', { x: left + 23, y: metaY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Rev:', { x: right - 22, y: metaY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, `KiCad E.D.A. ${options.kicadVersion}`.trim(), { x: left + 1, y: footerY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Id: 1/1', { x: right - 22, y: footerY }, viewport, 2, { x: 0, y: 1 });
}

function drawPageRect(
  graphic: Graphics,
  viewport: ReturnType<typeof createSchematicViewport>,
  x: number,
  y: number,
  width: number,
  height: number,
  lineWidth: number
): void {
  const topLeft = schematicPointToScreenPoint({ x, y }, viewport);
  graphic.rect(topLeft.x, topLeft.y, width * viewport.scale, height * viewport.scale).stroke(strokeStyle(SYMBOL_COLOR, lineWidth));
}

function drawPageLine(
  graphic: Graphics,
  viewport: ReturnType<typeof createSchematicViewport>,
  start: KicadPoint,
  end: KicadPoint,
  lineWidth: number
): void {
  const screenStart = schematicPointToScreenPoint(start, viewport);
  const screenEnd = schematicPointToScreenPoint(end, viewport);
  graphic.moveTo(screenStart.x, screenStart.y).lineTo(screenEnd.x, screenEnd.y).stroke(strokeStyle(SYMBOL_COLOR, lineWidth));
}

function drawWorksheetText(
  stage: Container,
  text: string,
  at: KicadPoint,
  viewport: ReturnType<typeof createSchematicViewport>,
  sizeMm: number,
  anchor: { readonly x: number; readonly y: number } = { x: 0.5, y: 0 },
  lineWidthMm = 0.1524
): void {
  const point = schematicPointToScreenPoint(at, viewport);
  const size = sizeMm * viewport.scale * WORKSHEET_TEXT_FONT_SCALE;
  drawStrokeText(stage, {
    text,
    x: point.x,
    y: point.y,
    size,
    color: SYMBOL_COLOR,
    anchor,
    verticalAlign: 'baseline',
    lineWidth: lineWidthMm * viewport.scale
  });
}

function drawSymbolInstance(
  stage: Container,
  symbol: SymbolIR,
  units: readonly SymbolUnitIR[],
  at: KicadAt,
  viewport: ReturnType<typeof createSchematicViewport>
): ScreenBounds {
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

  return boundsFromScreenPoints(screenPoints, Math.max(10, viewport.scale * 1.27));
}

function drawMissingSymbol(stage: Container, point: KicadPoint): ScreenBounds {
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

function drawSchematicProperty(
  stage: Container,
  property: PropertyIR,
  viewport: ReturnType<typeof createSchematicViewport>,
  rotationOffset = 0
): void {
  if (!property.at || property.hidden === true) {
    return;
  }
  const point = schematicPointToScreenPoint(property.at, viewport);
  const fontSize = kicadTextPx(property.effects?.font?.size?.y, viewport.scale);
  const rawRotation = property.at.rotation + rotationOffset;
  drawStrokeText(stage, {
    text: property.value,
    x: point.x,
    y: point.y,
    size: fontSize,
    color: LABEL_COLOR,
    anchor: { x: schematicTextAnchorX(property.effects?.justify, rawRotation), y: 0.5 },
    rotation: schematicTextRotationRadians(rawRotation),
    lineWidth: strokeTextWidth(viewport.scale)
  });
}

function drawPolyline(
  stage: Container,
  id: string,
  kind: string,
  points: readonly KicadPoint[],
  stroke: StrokeStyle | undefined,
  viewport: ReturnType<typeof createSchematicViewport>,
  selectedElementId: string,
  hoveredElementId: string,
  events: {
    readonly select: (event: SchematicElementSelectEvent) => void;
    readonly hover: (id: string) => void;
  }
): void {
  if (points.length < 2) {
    return;
  }
  const [first, ...rest] = points.map((point) => schematicPointToScreenPoint(point, viewport));
  if (!first) {
    return;
  }
  const graphic = new Graphics().moveTo(first.x, first.y);
  for (const point of rest) {
    graphic.lineTo(point.x, point.y);
  }
  graphic.stroke(strokeStyle(
    colorFromKiCad(stroke?.color, WIRE_COLOR),
    strokeWidth(stroke?.width, viewport.scale, kind === 'bus' ? DEFAULT_BUS_WIDTH_MM : DEFAULT_WIRE_WIDTH_MM)
  ));
  stage.addChild(graphic);

  const xs = [first, ...rest].map((point) => point.x);
  const ys = [first, ...rest].map((point) => point.y);
  addSelectionOverlay(
    stage,
    id,
    kind,
    Math.min(...xs) - 4,
    Math.min(...ys) - 4,
    Math.max(...xs) - Math.min(...xs) + 8,
    Math.max(...ys) - Math.min(...ys) + 8,
    selectedElementId,
    hoveredElementId,
    events
  );
}

function addSelectionOverlay(
  stage: Container,
  id: string,
  kind: string,
  x: number,
  y: number,
  width: number,
  height: number,
  selectedElementId: string,
  hoveredElementId: string,
  events: {
    readonly select: (event: SchematicElementSelectEvent) => void;
    readonly hover: (id: string) => void;
  }
): void {
  const overlay = new Graphics().rect(x, y, Math.max(width, 8), Math.max(height, 8)).fill({ color: 0xffffff, alpha: 0.001 });
  overlay.eventMode = 'static';
  overlay.cursor = 'pointer';
  overlay.on('pointerdown', () => {
    events.select({ id, kind });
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

function boundsFromScreenPoints(points: readonly KicadPoint[], padding: number): ScreenBounds {
  if (points.length === 0) {
    return { x: 0, y: 0, width: 1, height: 1 };
  }
  const minX = Math.min(...points.map((point) => point.x));
  const minY = Math.min(...points.map((point) => point.y));
  const maxX = Math.max(...points.map((point) => point.x));
  const maxY = Math.max(...points.map((point) => point.y));
  return {
    x: minX - padding,
    y: minY - padding,
    width: maxX - minX + padding * 2,
    height: maxY - minY + padding * 2
  };
}

function junctionRadiusPx(diameterMm: number | undefined, scale: number): number {
  const diameter = Math.max(diameterMm ?? DEFAULT_JUNCTION_DIAMETER_MM, DEFAULT_JUNCTION_DIAMETER_MM);
  return (diameter / 2) * scale;
}

function strokeWidth(width: number | undefined, scale: number, fallbackMm = DEFAULT_WIRE_WIDTH_MM): number {
  const kicadWidth = width === undefined || width === 0 ? fallbackMm : width;
  return Math.max(0, kicadWidth) * scale;
}

function strokeStyle(color: number, width: number, alpha = 1) {
  return {
    color,
    width,
    alpha,
    cap: 'round' as const,
    join: 'round' as const
  };
}

function fillStyle(type: string | undefined, color: readonly number[] | undefined) {
  if (type === 'none') {
    return { color: BODY_FILL, alpha: 0 };
  }
  if (type === 'outline') {
    return { color: colorFromKiCad(color, SYMBOL_COLOR), alpha: alphaFromKiCad(color, 1) };
  }
  return { color: colorFromKiCad(color, BODY_FILL), alpha: alphaFromKiCad(color, 1) };
}

function colorFromKiCad(color: readonly number[] | undefined, fallback: number): number {
  if (!color || color.length < 3 || alphaFromKiCad(color, 1) === 0) {
    return fallback;
  }
  const [red = 0, green = 0, blue = 0] = color;
  return (clampColor(red) << 16) + (clampColor(green) << 8) + clampColor(blue);
}

function alphaFromKiCad(color: readonly number[] | undefined, fallback: number): number {
  const alpha = color?.[3];
  if (alpha === undefined) {
    return fallback;
  }
  if (alpha > 1) {
    return Math.max(0, Math.min(1, alpha / 255));
  }
  return Math.max(0, Math.min(1, alpha));
}

function clampColor(value: number): number {
  return Math.max(0, Math.min(255, Math.round(value)));
}

function kicadTextPx(sizeMm: number | undefined, scale: number): number {
  return kicadStrokeTextSizeMm(sizeMm, DEFAULT_TEXT_SIZE_MM) * scale;
}

function strokeTextWidth(scale: number): number {
  return DEFAULT_WIRE_WIDTH_MM * scale;
}

function circleFromThreePoints(
  first: KicadPoint,
  second: KicadPoint,
  third: KicadPoint
): { readonly x: number; readonly y: number; readonly radius: number } | undefined {
  const determinant =
    2 *
    (first.x * (second.y - third.y) +
      second.x * (third.y - first.y) +
      third.x * (first.y - second.y));
  if (Math.abs(determinant) < 1e-6) {
    return undefined;
  }

  const firstSquare = first.x * first.x + first.y * first.y;
  const secondSquare = second.x * second.x + second.y * second.y;
  const thirdSquare = third.x * third.x + third.y * third.y;
  const x =
    (firstSquare * (second.y - third.y) +
      secondSquare * (third.y - first.y) +
      thirdSquare * (first.y - second.y)) /
    determinant;
  const y =
    (firstSquare * (third.x - second.x) +
      secondSquare * (first.x - third.x) +
      thirdSquare * (second.x - first.x)) /
    determinant;
  return {
    x,
    y,
    radius: Math.hypot(first.x - x, first.y - y)
  };
}

function angleBetweenCounterclockwise(start: number, middle: number, end: number): boolean {
  return normalizeAngle(middle - start) <= normalizeAngle(end - start);
}

function normalizeAngle(angle: number): number {
  return ((angle % TWO_PI) + TWO_PI) % TWO_PI;
}

function schematicTextRotationRadians(rawRotation: number): number {
  return (normalizeReadableTextRotation(-rawRotation) * Math.PI) / 180;
}

function normalizeReadableTextRotation(rotation: number): number {
  const normalized = normalizeRotationDegrees(rotation);
  return Math.abs(normalized) === 180 ? 0 : normalized;
}

function schematicTextAnchorX(justify: readonly string[] | undefined, rawRotation: number): number {
  const mirrored = Math.abs(normalizeRotationDegrees(rawRotation)) === 180;
  if (justify?.includes('left')) {
    return mirrored ? 1 : 0;
  }
  if (justify?.includes('right')) {
    return mirrored ? 0 : 1;
  }
  return 0.5;
}

function normalizeRotationDegrees(rotation: number): number {
  const normalized = ((rotation % 360) + 360) % 360;
  return normalized > 180 ? normalized - 360 : normalized;
}
