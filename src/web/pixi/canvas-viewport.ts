export interface CanvasViewportBounds {
  readonly minX: number;
  readonly minY: number;
  readonly maxX: number;
  readonly maxY: number;
}

export interface CanvasScreenSize {
  readonly width: number;
  readonly height: number;
}

export interface CanvasViewportState {
  readonly scale: number;
  readonly offsetX: number;
  readonly offsetY: number;
}

export interface CanvasViewportScaleOptions {
  readonly minScale?: number;
  readonly maxScale?: number;
  readonly originPx?: {
    readonly x: number;
    readonly y: number;
  };
}

export interface CanvasViewportFitOptions extends CanvasViewportScaleOptions {
  readonly paddingPx?: number;
}

export const MIN_CANVAS_SCALE = 0.2;
export const MAX_CANVAS_SCALE = 96;
const DEFAULT_FIT_PADDING_PX = 72;

// 通用 PixiJS 视口状态只描述屏幕投影层的缩放和平移，不携带任何 KiCad 业务语义。
// 符号和原理图可以共享这套交互规则，但仍由各自 IR/layout 负责真实坐标。
export function createInitialCanvasViewport(
  bounds: CanvasViewportBounds,
  screen: CanvasScreenSize,
  options: CanvasViewportFitOptions = {}
): CanvasViewportState {
  const widthMm = Math.max(bounds.maxX - bounds.minX, 1);
  const heightMm = Math.max(bounds.maxY - bounds.minY, 1);
  const paddingPx = options.paddingPx ?? DEFAULT_FIT_PADDING_PX;
  const availableWidth = Math.max(screen.width - paddingPx * 2, 1);
  const availableHeight = Math.max(screen.height - paddingPx * 2, 1);

  return {
    scale: clampCanvasScale(Math.min(availableWidth / widthMm, availableHeight / heightMm), options),
    offsetX: 0,
    offsetY: 0
  };
}

export function panCanvasViewport(
  state: CanvasViewportState,
  deltaPx: { readonly x: number; readonly y: number }
): CanvasViewportState {
  return {
    ...state,
    offsetX: state.offsetX + deltaPx.x,
    offsetY: state.offsetY + deltaPx.y
  };
}

export function zoomCanvasViewport(
  state: CanvasViewportState,
  anchorPx: { readonly x: number; readonly y: number },
  zoomFactor: number,
  options: CanvasViewportScaleOptions = {}
): CanvasViewportState {
  const nextScale = clampCanvasScale(state.scale * zoomFactor, options);
  const ratio = nextScale / state.scale;
  const originPx = options.originPx ?? { x: 0, y: 0 };

  return {
    scale: nextScale,
    offsetX: anchorPx.x - originPx.x - (anchorPx.x - originPx.x - state.offsetX) * ratio,
    offsetY: anchorPx.y - originPx.y - (anchorPx.y - originPx.y - state.offsetY) * ratio
  };
}

export function clampCanvasScale(scale: number, options: CanvasViewportScaleOptions = {}): number {
  if (!Number.isFinite(scale)) {
    return 1;
  }
  const minScale = options.minScale ?? MIN_CANVAS_SCALE;
  const maxScale = options.maxScale ?? MAX_CANVAS_SCALE;
  return Math.max(minScale, Math.min(maxScale, scale));
}
