import type { SchematicBounds } from '../render/schematic-layout.js';

export interface SchematicScreenSize {
  readonly width: number;
  readonly height: number;
}

export interface SchematicViewportState {
  readonly scale: number;
  readonly offsetX: number;
  readonly offsetY: number;
}

export const MIN_SCHEMATIC_SCALE = 0.2;
export const MAX_SCHEMATIC_SCALE = 96;
const FIT_PADDING_PX = 72;

/**
 * 根据 schematic bounds 和屏幕尺寸创建初始视口。
 */
export function createInitialSchematicViewport(
  bounds: SchematicBounds,
  screen: SchematicScreenSize
): SchematicViewportState {
  const widthMm = Math.max(bounds.maxX - bounds.minX, 1);
  const heightMm = Math.max(bounds.maxY - bounds.minY, 1);
  const availableWidth = Math.max(screen.width - FIT_PADDING_PX * 2, 1);
  const availableHeight = Math.max(screen.height - FIT_PADDING_PX * 2, 1);

  return {
    scale: clampSchematicScale(Math.min(availableWidth / widthMm, availableHeight / heightMm)),
    offsetX: 0,
    offsetY: 0
  };
}

/**
 * 按屏幕像素增量平移 schematic 视口。
 */
export function panSchematicViewport(
  state: SchematicViewportState,
  deltaPx: { readonly x: number; readonly y: number }
): SchematicViewportState {
  return {
    ...state,
    offsetX: state.offsetX + deltaPx.x,
    offsetY: state.offsetY + deltaPx.y
  };
}

/**
 * 围绕屏幕锚点缩放 schematic 视口。
 */
export function zoomSchematicViewport(
  state: SchematicViewportState,
  anchorPx: { readonly x: number; readonly y: number },
  zoomFactor: number
): SchematicViewportState {
  const nextScale = clampSchematicScale(state.scale * zoomFactor);
  const ratio = nextScale / state.scale;

  return {
    scale: nextScale,
    offsetX: anchorPx.x - (anchorPx.x - state.offsetX) * ratio,
    offsetY: anchorPx.y - (anchorPx.y - state.offsetY) * ratio
  };
}

/**
 * 将 schematic 缩放值限制在固定交互范围内，非法输入回退为 1。
 */
export function clampSchematicScale(scale: number): number {
  if (!Number.isFinite(scale)) {
    return 1;
  }
  return Math.max(MIN_SCHEMATIC_SCALE, Math.min(MAX_SCHEMATIC_SCALE, scale));
}
