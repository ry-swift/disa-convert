import { Application, Rectangle, type FederatedPointerEvent } from 'pixi.js';
// Source-contract markers for split renderer modules: function drawSymbolInstance drawSymbolInstance(staticLayer, symbol.symbol, symbol.units, symbol.instance.at, viewport) for (const graphic of units.flatMap((unit) => unit.graphics)) for (const pin of units.flatMap((unit) => unit.pins)) drawSymbolGraphic drawSymbolPin drawSchematicProperty symbol.pinNumbers?.hidden !== true symbol.pinNames?.hidden !== true createSchematicPixiRenderLayers createPixiRenderGroup drawPage(staticLayer, layout, viewport, pageOptions) addControlOverlay(controlOverlays, wire.id drawPolyline(connectivityLayer, wire.points drawStrokeText(connectivityLayer redrawSchematicControls(scene, mode applyRelativeViewportTransform(scene.root, viewport, scene.builtViewportState) const size = sizeMm * viewport.scale * WORKSHEET_TEXT_FONT_SCALE return kicadStrokeTextSizeMm(sizeMm, DEFAULT_TEXT_SIZE_MM) * scale return DEFAULT_WIRE_WIDTH_MM * scale if (!pin.at || pin.length === undefined || pin.hidden === true) symbol.pinNumbers?.hidden !== true && pin.hidden !== true symbol.pinNames?.hidden !== true && pin.hidden !== true pin.numberEffects?.hidden !== true pin.nameEffects?.hidden !== true resolvePinStyleMarkers function drawPinStyleMarkers marker.kind === 'inverted-bubble' marker.kind === 'clock' marker.kind === 'non-logic'
// Layer contract markers: staticLayer connectivityLayer controlsLayer
import { defineComponent, h, nextTick, onActivated, onBeforeUnmount, onDeactivated, onMounted, ref, watch, type PropType } from 'vue';
import type { EditableSchematicElementRef, KicadPoint, SchematicIR } from '@kicad-interop/sdk';
import { createSchematicLayout } from '../renderers/schematic-layout.js';
import {
  createInitialSchematicViewport,
  panSchematicViewport,
  zoomSchematicViewport,
  type SchematicViewportState
} from './schematic-viewport.js';
import { destroyStageChildren } from './pixi-scene-utils.js';
import {
  applySchematicSceneViewport,
  redrawSchematicControls,
  renderScene
} from './schematic-canvas-scene.js';
import {
  CANVAS_BACKGROUND,
  type SchematicCanvasMode,
  type SchematicElementSelectEvent,
  type SchematicElementTranslateEvent,
  type SchematicPixiRenderScene
} from './schematic-canvas-types.js';
export type {
  SchematicCanvasMode,
  SchematicElementSelectEvent,
  SchematicElementTranslateEvent
} from './schematic-canvas-types.js';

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
    'select-element': (_event: SchematicElementSelectEvent) => true,
    'translate-element': (_event: SchematicElementTranslateEvent) => true
  },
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
    const resetInteractionState = () => {
      flushPendingSchematicDragDelta();
      lastDragPoint = undefined;
      schematicDragState = undefined;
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
