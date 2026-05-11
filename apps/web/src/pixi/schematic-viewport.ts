import { createSchematicViewport, type SchematicBounds } from '../renderers/schematic-layout.js';
import {
  MAX_CANVAS_SCALE,
  MIN_CANVAS_SCALE,
  clampCanvasScale,
  panCanvasViewport,
  zoomCanvasViewport,
  type CanvasScreenSize,
  type CanvasViewportState
} from './canvas-viewport.js';

export interface SchematicScreenSize extends CanvasScreenSize {}

export type SchematicViewportState = CanvasViewportState;

export const MIN_SCHEMATIC_SCALE = MIN_CANVAS_SCALE;
export const MAX_SCHEMATIC_SCALE = MAX_CANVAS_SCALE;

/**
 * 根据 schematic bounds 和屏幕尺寸创建初始视口，交互数学复用通用 PixiJS canvas 视口实现。
 */
export function createInitialSchematicViewport(
  bounds: SchematicBounds,
  screen: SchematicScreenSize
): SchematicViewportState {
  const viewport = createSchematicViewport(bounds, {
    widthPx: screen.width,
    heightPx: screen.height
  });
  const scale = clampCanvasScale(viewport.scale);

  // 原理图投影使用左上角作为屏幕原点；这里补偿 fit 后剩余空间，
  // 让整张图纸或内容 bounds 首次进入画布时位于可视区域中央。
  return {
    scale,
    offsetX: (screen.width - viewport.width * scale) / 2,
    offsetY: (screen.height - viewport.height * scale) / 2
  };
}

/**
 * 按屏幕像素增量平移 schematic 视口。
 */
export function panSchematicViewport(
  state: SchematicViewportState,
  deltaPx: { readonly x: number; readonly y: number }
): SchematicViewportState {
  return panCanvasViewport(state, deltaPx);
}

/**
 * 围绕屏幕锚点缩放 schematic 视口；schematic 使用左上角投影原点。
 */
export function zoomSchematicViewport(
  state: SchematicViewportState,
  anchorPx: { readonly x: number; readonly y: number },
  zoomFactor: number
): SchematicViewportState {
  return zoomCanvasViewport(state, anchorPx, zoomFactor);
}

/**
 * 将 schematic 缩放值限制在固定交互范围内，非法输入回退为 1。
 */
export function clampSchematicScale(scale: number): number {
  return clampCanvasScale(scale);
}
