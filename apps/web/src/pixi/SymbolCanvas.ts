import { Application, type FederatedPointerEvent } from 'pixi.js';
// Source-contract markers for split scene modules: cacheStableLayer(contentLayer, true) redrawSymbolControls(scene, props.selectedElementId, handlers)
import { defineComponent, h, nextTick, onActivated, onBeforeUnmount, onDeactivated, onMounted, ref, watch, type PropType } from 'vue';
import type { EditableSymbolElementRef, KicadPoint, SymbolLibraryIR } from '@kicad-interop/sdk';
import { createSymbolLayout } from '../renderers/symbol-layout.js';
import {
  createInitialCanvasViewport,
  panCanvasViewport,
  zoomCanvasViewport,
  type CanvasViewportState
} from './canvas-viewport.js';
import {
  applySymbolSceneViewport,
  ensureSymbolPixiGlyphCoverage,
  redrawSymbolControls,
  renderOptions,
  renderScene
} from './symbol-canvas-scene.js';
import { destroyStageChildren } from './pixi-scene-utils.js';
import {
  CANVAS_BACKGROUND,
  INITIAL_SYMBOL_MM_TO_PX,
  MAX_SYMBOL_MM_TO_PX,
  type InteractionHandlers,
  type SymbolCanvasMode,
  type SymbolElementTranslateEvent,
  type SymbolPixiRenderScene
} from './symbol-canvas-types.js';
export type { SymbolCanvasMode, SymbolElementTranslateEvent } from './symbol-canvas-types.js';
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
    'select-element': (_ref: EditableSymbolElementRef) => true,
    'translate-element': (_event: SymbolElementTranslateEvent) => true
  },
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
    const renderControlsOnly = () => {
      if (!scene) {
        void rebuildScene();
        return;
      }
      redrawSymbolControls(scene, props.selectedElementId, handlers);
    };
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
    const resetInteractionState = () => {
      flushPendingDragDelta();
      dragState = undefined;
      lastPanPoint = undefined;
    };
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
    const resizeCanvasToHost = () => {
      if (!app?.renderer || !host.value) {
        return;
      }
      const { width, height } = host.value.getBoundingClientRect();
      if (width > 0 && height > 0) {
        app.renderer.resize(width, height);
      }
    };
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
      pointerUp: () => {
        flushPendingDragDelta();
        dragState = undefined;
      }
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
