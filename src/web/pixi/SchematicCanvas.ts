import { Application, Container, Graphics, Rectangle, type FederatedPointerEvent } from 'pixi.js';
import { defineComponent, h, nextTick, onActivated, onBeforeUnmount, onDeactivated, onMounted, ref, watch, type PropType } from 'vue';
import type {
  EditableSchematicElementRef,
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint,
  PinIR,
  PropertyIR,
  SchematicIR,
  StrokeStyle,
  SymbolIR,
  SymbolUnitIR
} from '../../kicad/index.js';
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
import {
  angleBetweenCounterclockwise,
  circleFromThreePoints,
  colorFromKiCad,
  createKiCadFillStyle,
  createRoundedStrokeStyle as strokeStyle
} from './pixi-drawing-utils.js';

const CANVAS_BACKGROUND = '#f4f3ed';
const WIRE_COLOR = 0x009600;
const GRID_COLOR = 0xc8c8c8;
const SYMBOL_COLOR = 0x840000;
const LABEL_COLOR = 0x006464;
const SHEET_FILL = 0xffffc2;
const BODY_FILL = 0xffffc2;
const PIN_TEXT_COLOR = 0xa90000;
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

export interface SchematicElementTranslateEvent {
  readonly ref: EditableSchematicElementRef;
  readonly deltaMm: KicadPoint;
}

type SchematicCanvasMode = 'viewer' | 'editor';

interface SchematicPixiRenderLayers {
  readonly root: Container;
  readonly staticLayer: Container;
  readonly connectivityLayer: Container;
  readonly controlsLayer: Container;
}

interface SchematicControlOverlay {
  readonly id: string;
  readonly kind: string;
  readonly bounds: ScreenBounds;
}

interface SchematicPixiRenderScene extends SchematicPixiRenderLayers {
  readonly layout: SchematicRenderLayout;
  readonly controlOverlays: readonly SchematicControlOverlay[];
  readonly builtViewportState: SchematicViewportState;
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
      type: String as PropType<SchematicCanvasMode>,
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
    // 只向上层暴露 schematic IR 元素身份，不泄漏 PixiJS 舞台对象。
    'select-element': (_event: SchematicElementSelectEvent) => true,
    // 平移事件以 mm 增量表达，父组件负责通过 SchematicIR 命令更新业务真相。
    'translate-element': (_event: SchematicElementTranslateEvent) => true
  },
  /**
   * 初始化原理图 PixiJS 画布，并把 Vue props 投影为可缩放/平移的只读视图。
   */
  setup(props, { emit }) {
    const host = ref<HTMLDivElement | null>(null);
    let app: Application | undefined;
    let resizeObserver: ResizeObserver | undefined;
    let viewportState: SchematicViewportState | undefined;
    let scene: SchematicPixiRenderScene | undefined;
    let lastDragPoint: KicadPoint | undefined;
    let schematicDragState: { ref: EditableSchematicElementRef; lastGlobal: KicadPoint } | undefined;
    let hoveredElementId = '';
    let wheelTarget: HTMLDivElement | undefined;
    let wheelHandler: ((event: WheelEvent) => void) | undefined;
    let isCanvasActive = true;
    let isUnmounted = false;
    let pendingSchematicDragDelta: KicadPoint | undefined;
    let schematicDragFrame = 0;
    let resizeFrame = 0;

    /**
     * 从当前 SchematicIR 和页面元数据重建 PixiJS 内容层。
     */
    const rebuildScene = () => {
      if (!app) {
        return;
      }
      const layout = createSchematicLayout(props.ir);
      if (!viewportState) {
        viewportState = createInitialSchematicViewport(layout.bounds, app.screen);
      }
      scene = renderScene(
        app,
        layout,
        viewportState,
        {
          fileName: props.fileName,
          kicadVersion: props.kicadVersion,
          sheetPath: props.sheetPath
        },
        props.mode,
        props.selectedElementId,
        hoveredElementId,
        {
          select: (event) => emit('select-element', event),
          beginDrag: (ref, event) => {
            if (props.mode !== 'editor') {
              return;
            }
            event.stopPropagation();
            pendingSchematicDragDelta = undefined;
            if (schematicDragFrame !== 0) {
              window.cancelAnimationFrame(schematicDragFrame);
              schematicDragFrame = 0;
            }
            schematicDragState = {
              ref,
              lastGlobal: { x: event.global.x, y: event.global.y }
            };
            emit('select-element', { id: ref.id, kind: ref.kind });
          },
          hover: (id) => {
            hoveredElementId = id;
          }
        }
      );
      applySchematicSceneViewport(scene, viewportState);
    };

    /**
     * pan/zoom 只改变 root transform，不重新创建 PixiJS 图元。
     */
    const renderViewportOnly = () => {
      if (!viewportState) {
        return;
      }
      if (!scene) {
        rebuildScene();
        return;
      }
      applySchematicSceneViewport(scene, viewportState);
    };

    /**
     * 模式、选择或 hover 只影响 controlsLayer，静态内容层和连接层保持缓存。
     */
    const renderControlsOnly = () => {
      if (!scene) {
        rebuildScene();
        return;
      }
      redrawSchematicControls(scene, props.mode, props.selectedElementId, hoveredElementId, {
        select: (event) => emit('select-element', event),
        beginDrag: (ref, event) => {
          if (props.mode !== 'editor') {
            return;
          }
          event.stopPropagation();
          pendingSchematicDragDelta = undefined;
          if (schematicDragFrame !== 0) {
            window.cancelAnimationFrame(schematicDragFrame);
            schematicDragFrame = 0;
          }
          schematicDragState = {
            ref,
            lastGlobal: { x: event.global.x, y: event.global.y }
          };
          emit('select-element', { id: ref.id, kind: ref.kind });
        },
        hover: (id) => {
          hoveredElementId = id;
        }
      });
    };

    /**
     * 将原理图元素拖拽增量按浏览器帧合并，避免高频 pointermove 连续触发命令层和 Pixi 重建。
     */
    const queueSchematicDragDelta = (deltaMm: KicadPoint) => {
      pendingSchematicDragDelta = pendingSchematicDragDelta
        ? {
            x: pendingSchematicDragDelta.x + deltaMm.x,
            y: pendingSchematicDragDelta.y + deltaMm.y
          }
        : deltaMm;

      if (schematicDragFrame !== 0) {
        return;
      }
      schematicDragFrame = window.requestAnimationFrame(() => {
        schematicDragFrame = 0;
        flushPendingSchematicDragDelta();
      });
    };

    /**
     * 在拖拽结束、停用或卸载前提交最后一帧增量，确保 SchematicIR 与画布最终位置一致。
     */
    const flushPendingSchematicDragDelta = () => {
      if (schematicDragFrame !== 0) {
        window.cancelAnimationFrame(schematicDragFrame);
        schematicDragFrame = 0;
      }
      const deltaMm = pendingSchematicDragDelta;
      pendingSchematicDragDelta = undefined;
      if (!schematicDragState || !deltaMm || (deltaMm.x === 0 && deltaMm.y === 0)) {
        return;
      }
      emit('translate-element', {
        ref: schematicDragState.ref,
        deltaMm
      });
    };

    /**
     * 清理临时交互状态，避免 KeepAlive 停用期间保留半次拖拽事务。
     */
    const resetInteractionState = () => {
      flushPendingSchematicDragDelta();
      lastDragPoint = undefined;
      schematicDragState = undefined;
    };

    /**
     * 合并 ResizeObserver 连续通知，避免窗口/侧栏尺寸稳定前重复重建大原理图场景。
     */
    const scheduleResizeRebuild = () => {
      if (!app || !isCanvasActive || resizeFrame !== 0) {
        return;
      }
      resizeFrame = window.requestAnimationFrame(() => {
        resizeFrame = 0;
        if (!app || !isCanvasActive) {
          return;
        }
        viewportState = createInitialSchematicViewport(createSchematicLayout(props.ir).bounds, app.screen);
        rebuildScene();
      });
    };

    const cancelResizeRebuild = () => {
      if (resizeFrame !== 0) {
        window.cancelAnimationFrame(resizeFrame);
        resizeFrame = 0;
      }
    };

    /**
     * 当前 PixiJS 打包未挂载 Application resize 插件，激活时直接同步 renderer 尺寸。
     */
    const resizeCanvasToHost = () => {
      if (!app?.renderer || !host.value) {
        return;
      }
      const { width, height } = host.value.getBoundingClientRect();
      if (width > 0 && height > 0) {
        app.renderer.resize(width, height);
      }
    };

    /**
     * KeepAlive 重新激活后恢复 Pixi ticker，并按当前宿主尺寸刷新 viewport 投影。
     */
    const refreshActiveCanvas = () => {
      if (!app) {
        return;
      }
      app.ticker?.start();
      void nextTick(() => {
        if (!app || !isCanvasActive) {
          return;
        }
        app.resize?.();
        resizeCanvasToHost();
        renderViewportOnly();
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
        renderViewportOnly();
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
        if (schematicDragState && viewportState) {
          const next = { x: event.global.x, y: event.global.y };
          const deltaPx = {
            x: next.x - schematicDragState.lastGlobal.x,
            y: next.y - schematicDragState.lastGlobal.y
          };
          schematicDragState.lastGlobal = next;
          if (deltaPx.x !== 0 || deltaPx.y !== 0) {
            queueSchematicDragDelta({
              x: deltaPx.x / viewportState.scale,
              y: deltaPx.y / viewportState.scale
            });
          }
          return;
        }
        if (!lastDragPoint || !viewportState) {
          return;
        }
        const next = { x: event.global.x, y: event.global.y };
        viewportState = panSchematicViewport(viewportState, {
          x: next.x - lastDragPoint.x,
          y: next.y - lastDragPoint.y
        });
        lastDragPoint = next;
        renderViewportOnly();
      });
      app.stage.on('pointerup', () => {
        flushPendingSchematicDragDelta();
        lastDragPoint = undefined;
        schematicDragState = undefined;
      });
      app.stage.on('pointerupoutside', () => {
        flushPendingSchematicDragDelta();
        lastDragPoint = undefined;
        schematicDragState = undefined;
      });

      rebuildScene();
      resizeObserver = new ResizeObserver(() => {
        scheduleResizeRebuild();
      });
      resizeObserver.observe(host.value);

      if (!isCanvasActive || isUnmounted) {
        app.ticker?.stop();
      }
    });

    onActivated(() => {
      isCanvasActive = true;
      refreshActiveCanvas();
    });

    onDeactivated(() => {
      isCanvasActive = false;
      resetInteractionState();
      cancelResizeRebuild();
      app?.cancelResize?.();
      app?.ticker?.stop();
    });

    watch(
      () => [props.ir, props.fileName, props.kicadVersion, props.sheetPath] as const,
      () => rebuildScene()
    );

    watch(
      () => [props.mode, props.selectedElementId] as const,
      () => renderControlsOnly()
    );

    onBeforeUnmount(() => {
      isCanvasActive = false;
      isUnmounted = true;
      resetInteractionState();
      cancelResizeRebuild();
      resizeObserver?.disconnect();
      if (wheelTarget && wheelHandler) {
        wheelTarget.removeEventListener('wheel', wheelHandler);
      }
      app?.destroy({ removeView: true }, { children: true, texture: true, textureSource: true });
      app = undefined;
      scene = undefined;
    });

    return () => h('div', { ref: host, class: 'schematic-canvas', 'aria-label': 'PixiJS KiCad schematic preview' });
  }
});

/**
 * 将 schematic layout 渲染为 PixiJS 场景，舞台对象仅作为当前 IR 的投影缓存。
 */
function renderScene(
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
        drawSchematicProperty(staticLayer, property, viewport, symbol.instance.at.rotation);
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
  cacheStableLayer(staticLayer, true);
  cacheStableLayer(connectivityLayer, true);
  app.stage.addChild(world);
  return scene;
}

/**
 * 创建 PixiJS 原理图渲染层。Render group 让静态符号体、连接覆盖层和编辑命中层有清晰边界，
 * 后续引入 `cacheAsTexture` 时也只需要缓存可证明稳定的 staticLayer。
 */
function createSchematicPixiRenderLayers(): SchematicPixiRenderLayers {
  const root = new Container({ label: 'schematic-world', isRenderGroup: true });
  const staticLayer = new Container({ label: 'schematic-static-layer', isRenderGroup: true });
  const connectivityLayer = new Container({ label: 'schematic-connectivity-layer', isRenderGroup: true });
  const controlsLayer = new Container({ label: 'schematic-controls-layer', isRenderGroup: true });

  root.addChild(staticLayer, connectivityLayer, controlsLayer);

  return {
    root,
    staticLayer,
    connectivityLayer,
    controlsLayer
  };
}

/**
 * 记录可交互对象的命中范围，后续选择态或模式变化只刷新 controlsLayer。
 */
function addControlOverlay(
  overlays: SchematicControlOverlay[],
  id: string,
  kind: string,
  bounds: ScreenBounds | undefined
): void {
  if (!bounds) {
    return;
  }
  overlays.push({ id, kind, bounds });
}

/**
 * 将当前 viewport 映射为 root 的相对 transform，使 pan/zoom 不触发内容层重建。
 */
function applySchematicSceneViewport(
  scene: SchematicPixiRenderScene,
  viewport: SchematicViewportState
): void {
  const scaleRatio = viewport.scale / scene.builtViewportState.scale;

  scene.root.scale.set(scaleRatio);
  scene.root.position.set(
    viewport.offsetX - scene.builtViewportState.offsetX * scaleRatio,
    viewport.offsetY - scene.builtViewportState.offsetY * scaleRatio
  );
}

/**
 * 只重画交互覆盖层，保持 static/connectivity layer 的 cacheAsTexture 有效。
 */
function redrawSchematicControls(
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

/**
 * 对内容稳定层启用 PixiJS v8 cacheAsTexture。内容层重建即天然失效旧 cache。
 */
function cacheStableLayer(layer: Container, enabled: boolean): void {
  layer.cacheAsTexture(false);
  if (enabled && layer.children.length > 0) {
    layer.cacheAsTexture(true);
  }
}

/**
 * 场景重建前销毁旧 PixiJS 子树，释放 Graphics 与 cacheAsTexture 纹理，避免交互一段时间后出现资源型卡顿。
 */
function destroyStageChildren(stage: Container): void {
  const children = stage.removeChildren();
  for (const child of children) {
    child.destroy({ children: true, texture: true, textureSource: true });
  }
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

/**
 * 绘制纸张页面相关辅助层；无 paper 信息时跳过。
 */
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

/**
 * 绘制 KiCad 页面点阵网格。
 */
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

/**
 * 近似绘制 KiCad worksheet 外框、分区和标题栏。
 */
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

/**
 * 绘制页面右下角标题栏内容。
 */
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

/**
 * 绘制 worksheet 矩形框。
 */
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

/**
 * 绘制 worksheet 线段。
 */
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

/**
 * 使用 NewStroke 在页面坐标上绘制 worksheet 文本。
 */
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

/**
 * 渲染一个 schematic symbol instance，并返回其屏幕 bounds 供选择命中使用。
 */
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

/**
 * 绘制缺失库符号的占位图形。
 */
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

/**
 * 按 KiCad 图元类型绘制嵌入符号图形。
 */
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

/**
 * 绘制嵌入符号 rectangle。
 */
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

/**
 * 绘制嵌入符号 polyline 或闭合填充线。
 */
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

/**
 * 绘制嵌入符号 bezier；控制点不足时降级为 polyline。
 */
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

/**
 * 绘制嵌入符号三点弧，无法构圆时降级为折线。
 */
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

/**
 * 绘制嵌入符号文本，并叠加实例旋转。
 */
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

/**
 * 绘制嵌入符号 pin 主线、编号和名称。
 */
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

/**
 * 判断当前设置下是否绘制 pin number。
 */
function shouldDrawPinNumber(symbol: SymbolIR, pin: PinIR): boolean {
  return symbol.pinNumbers?.hidden !== true && pin.hidden !== true && pin.number !== undefined && pin.number !== '' && pin.numberEffects?.hidden !== true;
}

/**
 * 判断当前设置下是否绘制 pin name。
 */
function shouldDrawPinName(symbol: SymbolIR, pin: PinIR): boolean {
  return symbol.pinNames?.hidden !== true && pin.hidden !== true && pin.name !== undefined && pin.name !== '' && pin.nameEffects?.hidden !== true;
}

/**
 * 绘制 pin no-connect 叉号。
 */
function drawPinNoConnectMarker(stage: Container, point: KicadPoint, scale: number, color: number): void {
  const markerSize = PIN_NO_CONNECT_MARKER_HALF_SIZE_MM * scale;
  stage.addChild(new Graphics()
    .moveTo(point.x - markerSize, point.y - markerSize)
    .lineTo(point.x + markerSize, point.y + markerSize)
    .moveTo(point.x + markerSize, point.y - markerSize)
    .lineTo(point.x - markerSize, point.y + markerSize)
    .stroke(strokeStyle(color, strokeWidth(0, scale))));
}

/**
 * 绘制 schematic symbol/property 文本。
 */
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

/**
 * 绘制 wire、bus 或 bus_entry polyline，并注册选择命中区域。
 */
function drawPolyline(
  stage: Container,
  points: readonly KicadPoint[],
  stroke: StrokeStyle | undefined,
  viewport: ReturnType<typeof createSchematicViewport>,
  kind: 'wire' | 'bus'
): ScreenBounds | undefined {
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

/**
 * 添加透明选择覆盖层，用于 click/hover 事件分发。
 */
function addSelectionOverlay(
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

/**
 * 将 PixiJS selection kind 收窄为命令层支持的 schematic ref。
 */
function editableSchematicRef(kind: string, id: string): EditableSchematicElementRef | undefined {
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

/**
 * 根据屏幕点集计算 bounds 并加入 padding。
 */
function boundsFromScreenPoints(points: readonly KicadPoint[], padding: number): ScreenBounds {
  if (points.length === 0) {
    return { x: 0, y: 0, width: 1, height: 1 };
  }
  const first = points[0];
  if (!first) {
    return { x: 0, y: 0, width: 1, height: 1 };
  }
  let minX = first.x;
  let minY = first.y;
  let maxX = first.x;
  let maxY = first.y;
  for (let index = 1; index < points.length; index += 1) {
    const point = points[index];
    if (!point) {
      continue;
    }
    minX = Math.min(minX, point.x);
    minY = Math.min(minY, point.y);
    maxX = Math.max(maxX, point.x);
    maxY = Math.max(maxY, point.y);
  }
  return {
    x: minX - padding,
    y: minY - padding,
    width: maxX - minX + padding * 2,
    height: maxY - minY + padding * 2
  };
}

/**
 * 将 junction 直径 mm 转换为屏幕半径 px。
 */
function junctionRadiusPx(diameterMm: number | undefined, scale: number): number {
  const diameter = Math.max(diameterMm ?? DEFAULT_JUNCTION_DIAMETER_MM, DEFAULT_JUNCTION_DIAMETER_MM);
  return (diameter / 2) * scale;
}

/**
 * 将 KiCad mm 线宽转换为屏幕像素线宽。
 */
function strokeWidth(width: number | undefined, scale: number, fallbackMm = DEFAULT_WIRE_WIDTH_MM): number {
  const kicadWidth = width === undefined || width === 0 ? fallbackMm : width;
  return Math.max(0, kicadWidth) * scale;
}

/**
 * 创建 PixiJS 填充样式，兼容 KiCad none/outline/background 语义。
 */
function fillStyle(type: string | undefined, color: readonly number[] | undefined) {
  return createKiCadFillStyle(type, color, {
    transparentFallback: BODY_FILL,
    outlineFallback: SYMBOL_COLOR,
    fillFallback: BODY_FILL
  });
}

/**
 * 将 KiCad 文本字号转换为 PixiJS 屏幕字号。
 */
function kicadTextPx(sizeMm: number | undefined, scale: number): number {
  return kicadStrokeTextSizeMm(sizeMm, DEFAULT_TEXT_SIZE_MM) * scale;
}

/**
 * 计算 schematic NewStroke 文本线宽。
 */
function strokeTextWidth(scale: number): number {
  return DEFAULT_WIRE_WIDTH_MM * scale;
}

/**
 * 计算 schematic 文本最终旋转弧度，并保持倒置文本可读。
 */
function schematicTextRotationRadians(rawRotation: number): number {
  return (normalizeReadableTextRotation(-rawRotation) * Math.PI) / 180;
}

/**
 * 将 180 度倒置文本归零，贴近 KiCad 可读文本策略。
 */
function normalizeReadableTextRotation(rotation: number): number {
  const normalized = normalizeRotationDegrees(rotation);
  return Math.abs(normalized) === 180 ? 0 : normalized;
}

/**
 * 根据 justify 和原始旋转计算 NewStroke 水平锚点。
 */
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

/**
 * 将角度规整到 [-180, 180]。
 */
function normalizeRotationDegrees(rotation: number): number {
  const normalized = ((rotation % 360) + 360) % 360;
  return normalized > 180 ? normalized - 360 : normalized;
}
