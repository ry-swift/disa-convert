import type { Container, FederatedPointerEvent } from 'pixi.js';
import type { EditableSymbolElementRef, KicadPoint } from '@kicad-interop/sdk';
import type { createSymbolLayout } from '../renderers/symbol-layout.js';
import type { CanvasViewportState } from './canvas-viewport.js';

export const MAX_SYMBOL_MM_TO_PX = 46;
export const INITIAL_SYMBOL_MM_TO_PX = 24;
export const CANVAS_BACKGROUND = '#f4f3ed';
export const GRID_COLOR = 0xc3c6c5;
export const AXIS_COLOR = 0x3944c9;
export const BODY_FILL = 0xffffc2;
export const KICAD_RED = 0x840000;
export const KICAD_PIN_TEXT = 0xa90000;
export const KICAD_GREEN = 0x006464;
export const HIDDEN_GREY = 0xb8b8b8;
export const SELECTED_COLOR = 0x1f6feb;

export type SymbolCanvasMode = 'kicad-svg' | 'editor';

export interface SymbolElementTranslateEvent {
  readonly ref: EditableSymbolElementRef;
  readonly deltaMm: KicadPoint;
}

export interface RenderOptions {
  readonly mode: SymbolCanvasMode;
  readonly showGrid: boolean;
  readonly showHiddenProperties: boolean;
  readonly showElectricalLabels: boolean;
  readonly showPinEndpointCircles: boolean;
  readonly hiddenPinsGrey: boolean;
  readonly referenceSuffix: boolean;
}

export interface InteractionHandlers {
  readonly pointerDown: (ref: EditableSymbolElementRef, event: FederatedPointerEvent) => void;
  readonly pointerMove: (event: FederatedPointerEvent) => boolean;
  readonly pointerUp: () => void;
}

export interface SymbolPixiRenderScene {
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

export type SymbolTransform = (point: { x: number; y: number }) => { x: number; y: number };
