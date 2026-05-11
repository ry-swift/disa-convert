import { Application, Container, Graphics, Rectangle, type FederatedPointerEvent } from 'pixi.js';
import { defineComponent, h, nextTick, onActivated, onBeforeUnmount, onDeactivated, onMounted, ref, watch, type PropType } from 'vue';
import type {
  EditableSymbolElementRef,
  KicadGraphicItemAst,
  KicadPoint,
  PinIR,
  PropertyIR,
  SymbolLibraryIR
} from '@kicad-interop/sdk';
import { createSymbolLayout, pinEndPoint, pinNumberPlacement, rectangleCorners } from '../renderers/symbol-layout.js';
import { ensureStrokeGlyphCoverage } from '../renderers/newstroke-text.js';
import {
  createInitialCanvasViewport,
  panCanvasViewport,
  zoomCanvasViewport,
  type CanvasViewportState
} from './canvas-viewport.js';
import { drawStrokeText, kicadStrokeTextSizeMm, measureStrokeText } from './newstroke-font.js';
import {
  angleBetweenCounterclockwise,
  circleFromThreePoints,
  colorFromKiCad,
  createKiCadFillStyle,
  createRoundedStrokeStyle as strokeStyle,
  kicadStrokeWidthPx
} from './pixi-drawing-utils.js';
import {
  applyRelativeViewportTransform,
  cacheStableLayer,
  createPixiRenderGroup,
  destroyStageChildren,
  normalizeScreenBounds,
  screenBoundsFromPoints,
  type PixiScreenBounds
} from './pixi-scene-utils.js';

const MAX_SYMBOL_MM_TO_PX = 46;
const INITIAL_SYMBOL_MM_TO_PX = 24;
const CANVAS_BACKGROUND = '#f4f3ed';
const GRID_COLOR = 0xc3c6c5;
const AXIS_COLOR = 0x3944c9;
const BODY_FILL = 0xffffc2;
const KICAD_RED = 0x840000;
const KICAD_PIN_TEXT = 0xa90000;
const KICAD_GREEN = 0x006464;
const HIDDEN_GREY = 0xb8b8b8;
const SELECTED_COLOR = 0x1f6feb;

export type SymbolCanvasMode = 'kicad-svg' | 'editor';

export interface SymbolElementTranslateEvent {
  readonly ref: EditableSymbolElementRef;
  readonly deltaMm: KicadPoint;
}

export const SymbolCanvas = defineComponent({
  name: 'SymbolCanvas',
  props: {
    ir: {
      type: Object as PropType<SymbolLibraryIR>,
      required: true
    },
    mode: {
      type: String as PropType<SymbolCanvasMode>,
      default: 'kicad-svg'
    },
    selectedElementId: {
      type: String,
      default: ''
    }
  },
  emits: {
    // 选择事件只传递 IR 元素引用，避免把 PixiJS DisplayObject 暴露给上层业务。
    'select-element': (_ref: EditableSymbolElementRef) => true,
    // 平移事件以 mm 增量表达，调用方负责更新 SymbolLibraryIR。
    'translate-element': (_event: SymbolElementTranslateEvent) => true
  },
  /**
   * 初始化 PixiJS 符号画布，并把 Vue props 投影为只读渲染场景。
   */
  setup(props, { emit }) {
    const host = ref<HTMLDivElement | null>(null);
    let app: Application | undefined;
    let resizeObserver: ResizeObserver | undefined;
    let dragState: { ref: EditableSymbolElementRef; lastGlobal: KicadPoint } | undefined;
    let viewportState: CanvasViewportState | undefined;
    let scene: SymbolPixiRenderScene | undefined;
    let lastPanPoint: KicadPoint | undefined;
    let currentScale = 1;
    let wheelTarget: HTMLDivElement | undefined;
    let wheelHandler: ((event: WheelEvent) => void) | undefined;
    let isCanvasActive = true;
    let isUnmounted = false;
    let pendingDragDelta: KicadPoint | undefined;
    let dragFrame = 0;
    let resizeFrame = 0;
    let sceneRenderRequest = 0;

    /**
     * 从当前 IR 和显示模式重建 PixiJS 内容层。只有 IR、模式或画布尺寸变化才走这里。
     */
    const rebuildScene = async () => {
      const targetApp = app;
      if (!targetApp) {
        return;
      }
      const request = ++sceneRenderRequest;
      const library = props.ir;
      const mode = props.mode;
      if (!library.symbols[0]) {
        if (dragFrame !== 0) {
          window.cancelAnimationFrame(dragFrame);
          dragFrame = 0;
        }
        pendingDragDelta = undefined;
        dragState = undefined;
        lastPanPoint = undefined;
        destroyStageChildren(targetApp.stage);
        viewportState = undefined;
        scene = undefined;
        currentScale = 1;
        return;
      }
      const layout = createSymbolLayout(library);
      if (!viewportState) {
        viewportState = createInitialCanvasViewport(layout.bounds, targetApp.screen, {
          fitMaxScale: INITIAL_SYMBOL_MM_TO_PX,
          maxScale: MAX_SYMBOL_MM_TO_PX
        });
      }
      const viewport = viewportState;
      const options = renderOptions(mode);

      try {
        await ensureSymbolPixiGlyphCoverage(layout, options);
      } catch (error) {
        console.warn('加载 KiCad NewStroke 字形失败，PixiJS 将使用当前可用字形渲染。', error);
      }
      if (
        request !== sceneRenderRequest
        || app !== targetApp
        || isUnmounted
        || props.ir !== library
        || props.mode !== mode
        || viewportState !== viewport
      ) {
        return;
      }

      currentScale = viewport.scale;
      scene = renderScene(targetApp, layout, mode, props.selectedElementId, viewport, handlers);
      applySymbolSceneViewport(scene, viewport, targetApp.screen);
    };

    /**
     * 高频 viewport 更新只改 root transform，避免重新创建 Graphics/Text/Container。
     */
    const renderViewportOnly = () => {
      if (!app || !viewportState) {
        return;
      }
      if (!scene) {
        void rebuildScene();
        return;
      }
      currentScale = viewportState.scale;
      applySymbolSceneViewport(scene, viewportState, app.screen);
    };

    /**
     * 选择态只影响交互覆盖层，不需要重建静态图元和文本层。
     */
    const renderControlsOnly = () => {
      if (!scene) {
        void rebuildScene();
        return;
      }
      redrawSymbolControls(scene, props.selectedElementId, handlers);
    };

    /**
     * 将高频拖拽增量合并到浏览器下一帧，避免每个 pointermove 都触发 IR 更新和整场景重建。
     */
    const queueDragDelta = (deltaMm: KicadPoint) => {
      pendingDragDelta = pendingDragDelta
        ? {
            x: pendingDragDelta.x + deltaMm.x,
            y: pendingDragDelta.y + deltaMm.y
          }
        : deltaMm;

      if (dragFrame !== 0) {
        return;
      }
      dragFrame = window.requestAnimationFrame(() => {
        dragFrame = 0;
        flushPendingDragDelta();
      });
    };

    /**
     * 在拖拽结束或组件停用前同步提交剩余增量，保证 IR 坐标不丢失。
     */
    const flushPendingDragDelta = () => {
      if (dragFrame !== 0) {
        window.cancelAnimationFrame(dragFrame);
        dragFrame = 0;
      }
      const deltaMm = pendingDragDelta;
      pendingDragDelta = undefined;
      if (!dragState || !deltaMm || (deltaMm.x === 0 && deltaMm.y === 0)) {
        return;
      }
      emit('translate-element', {
        ref: dragState.ref,
        deltaMm
      });
    };

    /**
     * 清理临时交互状态，避免 KeepAlive 停用期间保留半次拖拽事务。
     */
    const resetInteractionState = () => {
      flushPendingDragDelta();
      dragState = undefined;
      lastPanPoint = undefined;
    };

    /**
     * ResizeObserver 在布局稳定前可能连续触发；按帧合并后只重建一次 Pixi 场景。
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
        viewportState = undefined;
        void rebuildScene();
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

    const handlers: InteractionHandlers = {
      /**
       * 开始拖拽可编辑元素，并同步当前选择。
       */
      pointerDown: (ref, event) => {
        event.stopPropagation();
        pendingDragDelta = undefined;
        if (dragFrame !== 0) {
          window.cancelAnimationFrame(dragFrame);
          dragFrame = 0;
        }
        dragState = {
          ref,
          lastGlobal: { x: event.global.x, y: event.global.y }
        };
        emit('select-element', ref);
      },
      /**
       * 将屏幕拖拽增量换算为 KiCad mm 增量并上抛给 IR 更新层。
       */
      pointerMove: (event) => {
        if (!dragState) {
          return false;
        }

        const nextGlobal = { x: event.global.x, y: event.global.y };
        const deltaPx = {
          x: nextGlobal.x - dragState.lastGlobal.x,
          y: nextGlobal.y - dragState.lastGlobal.y
        };
        if (deltaPx.x === 0 && deltaPx.y === 0) {
          return true;
        }

        dragState.lastGlobal = nextGlobal;
        queueDragDelta({
          x: deltaPx.x / currentScale,
          y: -deltaPx.y / currentScale
        });
        return true;
      },
      /**
       * 结束当前拖拽事务。
       */
      pointerUp: () => {
        flushPendingDragDelta();
        dragState = undefined;
      }
    };

    // PixiJS 只在组件挂载后创建真实 canvas。
    // 初始化完成后立即按当前 IR 渲染一次，后续尺寸变化或模式变化都重新从 IR 投影，避免持久化依赖舞台对象。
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
        viewportState = zoomCanvasViewport(
          viewportState,
          anchor,
          event.deltaY < 0 ? 1.1 : 0.9,
          {
            maxScale: MAX_SYMBOL_MM_TO_PX,
            originPx: {
              x: app?.screen.width ? app.screen.width / 2 : 0,
              y: app?.screen.height ? app.screen.height / 2 : 0
            }
          }
        );
        renderViewportOnly();
      };
      wheelTarget = host.value;

      host.value.appendChild(app.canvas);
      wheelTarget.addEventListener('wheel', wheelHandler, { passive: false });

      app.stage.on('pointerdown', (event: FederatedPointerEvent) => {
        lastPanPoint = { x: event.global.x, y: event.global.y };
      });
      app.stage.on('globalpointermove', (event: FederatedPointerEvent) => {
        if (handlers.pointerMove(event)) {
          return;
        }
        if (!lastPanPoint || !viewportState) {
          return;
        }
        const next = { x: event.global.x, y: event.global.y };
        viewportState = panCanvasViewport(viewportState, {
          x: next.x - lastPanPoint.x,
          y: next.y - lastPanPoint.y
        });
        lastPanPoint = next;
        renderViewportOnly();
      });
      app.stage.on('pointerup', () => {
        lastPanPoint = undefined;
        handlers.pointerUp();
      });
      app.stage.on('pointerupoutside', () => {
        lastPanPoint = undefined;
        handlers.pointerUp();
      });

      void rebuildScene();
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
      () => [props.ir, props.mode] as const,
      () => {
        if (app) {
          void rebuildScene();
        }
      }
    );

    watch(
      () => props.selectedElementId,
      () => {
        if (app) {
          renderControlsOnly();
        }
      }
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
      sceneRenderRequest += 1;
      app?.destroy({ removeView: true }, { children: true, texture: true, textureSource: true });
      app = undefined;
      scene = undefined;
    });

    return () => h('div', { ref: host, class: 'symbol-canvas', 'aria-label': 'PixiJS KiCad symbol preview' });
  }
});

interface RenderOptions {
  readonly mode: SymbolCanvasMode;
  readonly showGrid: boolean;
  readonly showHiddenProperties: boolean;
  readonly showElectricalLabels: boolean;
  readonly showPinEndpointCircles: boolean;
  readonly hiddenPinsGrey: boolean;
  readonly referenceSuffix: boolean;
}

interface InteractionHandlers {
  readonly pointerDown: (ref: EditableSymbolElementRef, event: FederatedPointerEvent) => void;
  readonly pointerMove: (event: FederatedPointerEvent) => boolean;
  readonly pointerUp: () => void;
}

interface SymbolPixiRenderScene {
  readonly root: Container;
  readonly gridLayer: Container;
  readonly contentLayer: Container;
  readonly controlsLayer: Container;
  readonly layout: ReturnType<typeof createSymbolLayout>;
  readonly options: RenderOptions;
  readonly builtViewport: CanvasViewportState;
  readonly screen: {
    readonly width: number;
    readonly height: number;
  };
}

// Symbol IR -> layout -> PixiJS scene：
// 这里是 Web 端当前的最终投影层。它先清空旧舞台，再从 IR 重新生成 layout、计算缩放和坐标变换，
// 最后按图元、pin、属性的绘制顺序创建 PixiJS Graphics/Container。业务真相仍然只在 IR 中。
/**
 * 将符号 layout 渲染为 PixiJS 场景，所有舞台对象都是 IR 的临时投影。
 */
function renderScene(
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
  // KiCad 使用 mm 世界坐标，Canvas/PixiJS 使用屏幕像素坐标：
  // X 轴保持向右，Y 轴在屏幕空间翻转，并按 bounds 居中后统一缩放。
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

/**
 * 创建符号画布的场景层级。root 作为唯一 viewport transform 节点；
 * grid/content 可缓存，controls 保持可交互且不参与纹理缓存。
 */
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

/**
 * 将当前 viewport 映射为 root 的相对 transform。场景内容仍保持按 builtViewport 绘制，
 * 因而 pan/zoom 不会重新分配 Graphics/Text/Container。
 */
function applySymbolSceneViewport(
  scene: SymbolPixiRenderScene,
  viewport: CanvasViewportState,
  screen: { readonly width: number; readonly height: number }
): void {
  applyRelativeViewportTransform(scene.root, viewport, scene.builtViewport, {
    x: screen.width / 2,
    y: screen.height / 2
  });
}

/**
 * 仅刷新编辑命中层。选择变化会重画 controlsLayer，但不会触碰已缓存的符号静态内容。
 */
function redrawSymbolControls(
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

// 两种显示模式只影响投影细节：
// `kicad-svg` 尽量接近 KiCad 导出外观，`editor` 增加网格、端点和电气类型等轻量编辑辅助信息。
/**
 * 根据画布模式生成渲染开关。
 */
function renderOptions(mode: SymbolCanvasMode): RenderOptions {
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

/**
 * 在创建 PixiJS 文本路径前补齐 NewStroke 字形。
 *
 * SymbolCanvas 可能因动态 import、工作台切换或模式切换才首次进入编辑态；如果这里不先准备中文电气类型标签，
 * `layoutStrokeText()` 会在缺字形时退回问号 glyph，导致首次 Pixi 画面出现 `??`。
 */
async function ensureSymbolPixiGlyphCoverage(
  layout: ReturnType<typeof createSymbolLayout>,
  options: RenderOptions
): Promise<void> {
  const uniqueTexts = [...new Set(collectSymbolPixiStrokeTexts(layout, options).filter((text) => text.length > 0))];
  if (uniqueTexts.length === 0) {
    return;
  }

  await Promise.all(uniqueTexts.map((text) => ensureStrokeGlyphCoverage(text)));
}

/**
 * 收集 Pixi 当前模式实际会绘制的 NewStroke 文本，避免为隐藏图元或未显示辅助信息加载多余字形。
 */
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

/**
 * 绘制编辑模式网格和 X/Y 轴辅助线。
 */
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

/**
 * 返回正模结果，用于让网格原点在平移后仍稳定对齐。
 */
function positiveModulo(value: number, divisor: number): number {
  return ((value % divisor) + divisor) % divisor;
}

/**
 * 为图元注册编辑模式命中区域和选择框。
 */
function registerGraphicInteraction(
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

/**
 * 为 pin 注册编辑模式命中区域和选择框。
 */
function registerPinInteraction(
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

/**
 * 为属性文本注册编辑模式命中区域和选择框。
 */
function registerLabelInteraction(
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

/**
 * 添加透明交互覆盖层；选中时额外绘制边框和拖拽手柄。
 */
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

/**
 * 估算图元在屏幕空间的交互边界。
 */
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

/**
 * 估算 NewStroke 文本在屏幕空间的交互边界。
 */
function textScreenBounds(text: string, point: { x: number; y: number }, fontSize: number, padding: number): PixiScreenBounds {
  const metrics = measureStrokeText(text, fontSize);
  return {
    x: point.x - metrics.width / 2 - padding,
    y: point.y - metrics.height / 2 - padding,
    width: metrics.width + padding * 2,
    height: metrics.height + padding * 2
  };
}

// 分派不同 KiCad 图元到对应绘制函数。
// 注意这里消费的是 AST/IR 派生出的几何语义，不反向修改 symbol 数据。
/**
 * 按 KiCad 图元类型绘制 PixiJS 图形。
 */
function drawGraphic(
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

/**
 * 绘制 rectangle，退化矩形按线段显示。
 */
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

/**
 * 绘制 polyline 或闭合填充多段线。
 */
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

/**
 * 绘制 bezier 曲线，控制点不足时降级为 polyline。
 */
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

// KiCad arc 用 start/mid/end 三点表达；PixiJS arc 需要圆心、半径和起止角。
// 三点共线时无法稳定求圆，降级为折线以保证画面可解释且不中断渲染。
/**
 * 绘制 KiCad 三点弧，必要时降级为折线。
 */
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

/**
 * 绘制图元文本，隐藏文本不进入 Pixi 投影。
 */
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

// pin 从连接点画到 pinEndPoint。不同模式下可以额外显示端点圆、电气类型和隐藏 pin 灰显，
// 但这些都只是编辑器可视化辅助，不会写回 IR。
/**
 * 绘制 pin 主线、no-connect 标记、编号和编辑辅助标签。
 */
function drawPin(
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

/**
 * 绘制 pin 的 no-connect 叉号。
 */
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

/**
 * 绘制 pin number，位置由共享 layout 规则计算。
 */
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

/**
 * 绘制编辑模式下的 pin 电气类型中文辅助标签。
 */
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

/**
 * 绘制属性文本，KiCad SVG 模式下会为 Reference 追加 `?` 以贴近当前样例显示。
 */
function drawLabel(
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

/**
 * 将 KiCad mm 线宽转换为屏幕像素线宽。
 */
function strokeWidth(width: number | undefined, scale: number): number {
  return kicadStrokeWidthPx(width, scale, 0.1524, 1.2);
}

/**
 * 创建 PixiJS 填充样式，兼容 KiCad none/outline/background 语义。
 */
function fillStyle(type: string | undefined, color: readonly number[] | undefined) {
  return createKiCadFillStyle(type, color, {
    transparentFallback: BODY_FILL,
    outlineFallback: KICAD_RED,
    fillFallback: BODY_FILL
  });
}

/**
 * 获取图元 stroke 颜色，缺失或透明时使用 KiCad 红色。
 */
function strokeColor(graphic: KicadGraphicItemAst): number {
  return colorFromKiCad(graphic.stroke?.color, KICAD_RED);
}

/**
 * 将 KiCad pin 电气类型映射为编辑器中文显示标签。
 */
function electricalTypeLabel(type: string): string {
  switch (type) {
    case 'input':
      return '输入';
    case 'bidirectional':
      return '双向';
    case 'tri_state':
      return '三态';
    case 'passive':
      return '无源';
    case 'power_in':
      return '电源输入';
    case 'power_out':
      return '电源输出';
    case 'output':
      return '输出';
    case 'open_collector':
      return '开集电极';
    case 'open_emitter':
      return '开射极';
    case 'no_connect':
      return '未连接';
    case 'unspecified':
      return '未指定';
    case 'free':
      return '自由';
    default:
      return type;
  }
}

/**
 * 计算属性文本的屏幕字号。
 */
function textSize(property: PropertyIR, scale: number): number {
  const base = property.effects?.font?.size?.y ?? 1.27;
  return kicadTextPx(base, scale);
}

/**
 * 将 KiCad 文本字号转换为 PixiJS 屏幕像素字号。
 */
function kicadTextPx(sizeMm: number | undefined, scale: number): number {
  return kicadStrokeTextSizeMm(sizeMm, 1.27) * scale;
}

/**
 * 根据文本字号和画布缩放计算 NewStroke 线宽。
 */
function strokeTextWidth(fontSize: number, scale: number): number {
  return Math.max(strokeWidth(0, scale), fontSize * 0.13);
}

/**
 * 生成属性显示文本，KiCad SVG 模式下对 Reference 使用样例兼容后缀。
 */
function propertyText(property: PropertyIR, options: RenderOptions): string {
  if (options.referenceSuffix && property.key === 'Reference' && property.value && !property.value.endsWith('?')) {
    return `${property.value}?`;
  }
  return property.value;
}
