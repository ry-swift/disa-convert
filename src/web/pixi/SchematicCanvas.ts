import { Application, Container, Graphics, Rectangle, type FederatedPointerEvent } from 'pixi.js';
import { defineComponent, h, onBeforeUnmount, onMounted, ref, watch, type PropType } from 'vue';
import type { KicadPoint, SchematicIR } from '../../kicad/index.js';
import {
  createSchematicLayout,
  createSchematicViewport,
  schematicPointToScreenPoint,
  type SchematicRenderLayout
} from '../render/schematic-layout.js';
import {
  createInitialSchematicViewport,
  panSchematicViewport,
  zoomSchematicViewport,
  type SchematicViewportState
} from './schematic-viewport.js';
import { drawStrokeText } from './newstroke-font.js';

const CANVAS_BACKGROUND = '#f4f3ed';
const WIRE_COLOR = 0x008484;
const SYMBOL_COLOR = 0x840000;
const LABEL_COLOR = 0x006464;
const SHEET_FILL = 0xffffc2;
const SELECTED_COLOR = 0x1f6feb;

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

    const render = () => {
      if (!app) {
        return;
      }
      const layout = createSchematicLayout(props.ir);
      if (!viewportState) {
        viewportState = createInitialSchematicViewport(layout.bounds, app.screen);
      }
      renderScene(app, layout, viewportState, props.selectedElementId, hoveredElementId, {
        select: (event) => emit('select-element', event),
        hover: (id) => {
          hoveredElementId = id;
          render();
        }
      });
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

      host.value.appendChild(app.canvas);
      app.canvas.addEventListener('wheel', (event) => {
        if (!viewportState) {
          return;
        }
        event.preventDefault();
        viewportState = zoomSchematicViewport(
          viewportState,
          { x: event.offsetX, y: event.offsetY },
          event.deltaY < 0 ? 1.1 : 0.9
        );
        render();
      }, { passive: false });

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
      () => [props.ir, props.selectedElementId] as const,
      () => render()
    );

    onBeforeUnmount(() => {
      resizeObserver?.disconnect();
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
  selectedElementId: string,
  hoveredElementId: string,
  events: {
    readonly select: (event: SchematicElementSelectEvent) => void;
    readonly hover: (id: string) => void;
  }
): void {
  app.stage.removeChildren();

  const viewport = createSchematicViewport(layout.bounds, {
    widthPx: app.screen.width,
    heightPx: app.screen.height,
    scale: state.scale,
    offsetX: state.offsetX,
    offsetY: state.offsetY
  });
  const world = new Container();

  for (const wire of layout.wires) {
    drawPolyline(world, wire.id, 'wire', wire.points, viewport, selectedElementId, hoveredElementId, events);
  }
  for (const bus of layout.buses) {
    drawPolyline(world, bus.id, 'bus', bus.points, viewport, selectedElementId, hoveredElementId, events);
  }
  for (const busEntry of layout.busEntries) {
    if (busEntry.at && 'size' in busEntry.item && busEntry.item.size) {
      drawPolyline(
        world,
        busEntry.id,
        'bus',
        [busEntry.at, { x: busEntry.at.x + busEntry.item.size.x, y: busEntry.at.y + busEntry.item.size.y }],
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
      const graphic = new Graphics().circle(point.x, point.y, 3).fill(WIRE_COLOR);
      world.addChild(graphic);
      addSelectionOverlay(world, junction.id, 'junction', point.x - 6, point.y - 6, 12, 12, selectedElementId, hoveredElementId, events);
    }
  }
  for (const noConnect of layout.noConnects) {
    if (noConnect.at) {
      const point = schematicPointToScreenPoint(noConnect.at, viewport);
      const graphic = new Graphics()
        .moveTo(point.x - 6, point.y - 6)
        .lineTo(point.x + 6, point.y + 6)
        .moveTo(point.x + 6, point.y - 6)
        .lineTo(point.x - 6, point.y + 6)
        .stroke({ color: WIRE_COLOR, width: 2 });
      world.addChild(graphic);
      addSelectionOverlay(world, noConnect.id, 'no-connect', point.x - 8, point.y - 8, 16, 16, selectedElementId, hoveredElementId, events);
    }
  }
  for (const sheet of layout.sheets) {
    if (sheet.at && sheet.size) {
      const topLeft = schematicPointToScreenPoint({ x: sheet.at.x, y: sheet.at.y + sheet.size.y }, viewport);
      const width = Math.max(sheet.size.x * viewport.scale, 1);
      const height = Math.max(sheet.size.y * viewport.scale, 1);
      const graphic = new Graphics()
        .rect(topLeft.x, topLeft.y, width, height)
        .fill({ color: SHEET_FILL, alpha: 0.35 })
        .stroke({ color: SYMBOL_COLOR, width: 1.5 });
      world.addChild(graphic);
      addSelectionOverlay(world, sheet.id, 'sheet', topLeft.x, topLeft.y, width, height, selectedElementId, hoveredElementId, events);
    }
  }
  for (const symbol of layout.symbols) {
    if (symbol.instance.at) {
      const point = schematicPointToScreenPoint(symbol.instance.at, viewport);
      const graphic = symbol.symbol
        ? new Graphics().rect(point.x - 10, point.y - 10, 20, 20).stroke({ color: SYMBOL_COLOR, width: 1.5 })
        : new Graphics()
          .rect(point.x - 10, point.y - 10, 20, 20)
          .moveTo(point.x - 10, point.y - 10)
          .lineTo(point.x + 10, point.y + 10)
          .moveTo(point.x + 10, point.y - 10)
          .lineTo(point.x - 10, point.y + 10)
          .stroke({ color: SYMBOL_COLOR, width: 1.5 });
      world.addChild(graphic);
      addSelectionOverlay(world, symbol.id, 'symbol-instance', point.x - 12, point.y - 12, 24, 24, selectedElementId, hoveredElementId, events);
    }
  }
  for (const label of [...layout.labels, ...layout.globalLabels, ...layout.hierarchicalLabels]) {
    if (label.at) {
      const point = schematicPointToScreenPoint(label.at, viewport);
      drawStrokeText(world, {
        text: label.text,
        x: point.x,
        y: point.y,
        size: Math.max(10, viewport.scale * 1.27),
        color: LABEL_COLOR
      });
    }
  }

  app.stage.addChild(world);
}

function drawPolyline(
  stage: Container,
  id: string,
  kind: string,
  points: readonly KicadPoint[],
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
  graphic.stroke({ color: kind === 'bus' ? WIRE_COLOR : WIRE_COLOR, width: kind === 'bus' ? 3 : 2 });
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
  overlay.on('pointerdown', (event) => {
    event.stopPropagation();
    events.select({ id, kind });
  });
  overlay.on('pointerover', () => {
    events.hover(id);
  });
  overlay.on('pointerout', () => {
    events.hover('');
  });
  stage.addChild(overlay);

  if (id === selectedElementId) {
    stage.addChild(new Graphics().rect(x, y, Math.max(width, 8), Math.max(height, 8)).stroke({ color: SELECTED_COLOR, width: 2 }));
  } else if (id === hoveredElementId) {
    stage.addChild(new Graphics().rect(x, y, Math.max(width, 8), Math.max(height, 8)).stroke({ color: SELECTED_COLOR, alpha: 0.45, width: 1 }));
  }
}
