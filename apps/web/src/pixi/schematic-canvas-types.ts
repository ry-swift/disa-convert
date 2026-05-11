import type { Container } from 'pixi.js';
import type { EditableSchematicElementRef, KicadPoint } from '@kicad-interop/sdk';
import type { SchematicRenderLayout } from '../renderers/schematic-layout.js';
import type { SchematicViewportState } from './schematic-viewport.js';
import type { PixiScreenBounds } from './pixi-scene-utils.js';

export const CANVAS_BACKGROUND = '#f4f3ed';
export const WIRE_COLOR = 0x009600;
export const SYMBOL_COLOR = 0x840000;
export const LABEL_COLOR = 0x006464;
export const SHEET_FILL = 0xffffc2;
export const BODY_FILL = 0xffffc2;
export const PIN_TEXT_COLOR = 0xa90000;
export const DEFAULT_WIRE_WIDTH_MM = 0.1524;
export const DEFAULT_BUS_WIDTH_MM = 0.3048;
export const DEFAULT_TEXT_SIZE_MM = 1.27;
export const DEFAULT_MARKER_SIZE_MM = 1.27;
export const DEFAULT_JUNCTION_DIAMETER_MM = 0.9144;
export const DEFAULT_WORKSHEET_STROKE_WIDTH_MM = 0.18;
export const WORKSHEET_TEXT_FONT_SCALE = 1;
export const PIN_NO_CONNECT_MARKER_HALF_SIZE_MM = 0.762;

export interface SchematicElementSelectEvent {
  readonly id: string;
  readonly kind: string;
}

export interface SchematicElementTranslateEvent {
  readonly ref: EditableSchematicElementRef;
  readonly deltaMm: KicadPoint;
}

export type SchematicCanvasMode = 'viewer' | 'editor';

export interface SchematicPixiRenderLayers {
  readonly root: Container;
  readonly staticLayer: Container;
  readonly connectivityLayer: Container;
  readonly controlsLayer: Container;
}

export interface SchematicControlOverlay {
  readonly id: string;
  readonly kind: string;
  readonly bounds: PixiScreenBounds;
}

export interface SchematicPixiRenderScene extends SchematicPixiRenderLayers {
  readonly layout: SchematicRenderLayout;
  readonly controlOverlays: readonly SchematicControlOverlay[];
  readonly builtViewportState: SchematicViewportState;
}
