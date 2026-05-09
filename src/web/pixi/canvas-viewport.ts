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
  readonly fitMaxScale?: number;
}

export const MIN_CANVAS_SCALE = 0.2;
export const MAX_CANVAS_SCALE = 96;
const DEFAULT_FIT_PADDING_PX = 72;

// 通用 PixiJS 视口状态只描述屏幕投影层的缩放和平移，不携带任何 KiCad 业务语义。
// 符号和原理图可以共享这套交互规则，但仍由各自 IR/layout 负责真实坐标。
/**
 * 根据内容 bounds 和屏幕尺寸创建初始 PixiJS 视口。
 *
 * @param bounds KiCad mm 世界坐标边界。
 * @param screen 当前 canvas 屏幕尺寸。
 * @param options 缩放上下限、padding 和缩放原点配置。
 * @returns 只包含缩放和平移的视口状态。
 */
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
  const fitMaxScale = normalizedPositiveNumber(options.fitMaxScale);
  const maxScale = fitMaxScale === undefined
    ? options.maxScale
    : Math.min(options.maxScale ?? fitMaxScale, fitMaxScale);
  const scaleOptions: CanvasViewportScaleOptions = maxScale === undefined
    ? options
    : { ...options, maxScale };

  return {
    scale: clampCanvasScale(Math.min(availableWidth / widthMm, availableHeight / heightMm), scaleOptions),
    offsetX: 0,
    offsetY: 0
  };
}

/**
 * 按屏幕像素增量平移视口，不改变业务坐标。
 */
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

/**
 * 围绕屏幕锚点缩放视口，并调整 offset 让锚点下的内容保持稳定。
 */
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

/**
 * 将缩放值限制在可交互范围内，非法输入回退为 1。
 */
export function clampCanvasScale(scale: number, options: CanvasViewportScaleOptions = {}): number {
  if (!Number.isFinite(scale)) {
    return 1;
  }
  const minScale = options.minScale ?? MIN_CANVAS_SCALE;
  const maxScale = options.maxScale ?? MAX_CANVAS_SCALE;
  return Math.max(minScale, Math.min(maxScale, scale));
}

/**
 * 读取正数配置项；非法值按未配置处理，避免坏配置把初始视口压成不可见。
 */
function normalizedPositiveNumber(value: number | undefined): number | undefined {
  return typeof value === 'number' && Number.isFinite(value) && value > 0 ? value : undefined;
}
