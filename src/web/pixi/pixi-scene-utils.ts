import { Container } from 'pixi.js';
import type { CanvasViewportState } from './canvas-viewport.js';

export interface PixiScreenBounds {
  readonly x: number;
  readonly y: number;
  readonly width: number;
  readonly height: number;
}

export interface PixiScreenPoint {
  readonly x: number;
  readonly y: number;
}

/**
 * 创建可作为 PixiJS render group 的场景容器，供符号和原理图画布共享层级约定。
 */
export function createPixiRenderGroup(label: string): Container {
  return new Container({ label, isRenderGroup: true });
}

/**
 * 根据当前 viewport 和建场景时的 viewport，只更新 root transform。
 */
export function applyRelativeViewportTransform(
  root: Container,
  viewport: CanvasViewportState,
  builtViewport: CanvasViewportState,
  origin: PixiScreenPoint = { x: 0, y: 0 }
): void {
  const scaleRatio = viewport.scale / builtViewport.scale;
  root.scale.set(scaleRatio);
  root.position.set(
    viewport.offsetX - builtViewport.offsetX * scaleRatio + origin.x * (1 - scaleRatio),
    viewport.offsetY - builtViewport.offsetY * scaleRatio + origin.y * (1 - scaleRatio)
  );
}

/**
 * 对可证明稳定的 PixiJS 层启用 v8 cacheAsTexture；空层或动态层保持未缓存。
 */
export function cacheStableLayer(layer: Container, enabled: boolean): void {
  layer.cacheAsTexture(false);
  if (enabled && layer.children.length > 0) {
    layer.cacheAsTexture(true);
  }
}

/**
 * 场景重建前销毁舞台子树，释放 Graphics、纹理和 texture source。
 */
export function destroyStageChildren(stage: Container): void {
  const children = stage.removeChildren();
  for (const child of children) {
    child.destroy({ children: true, texture: true, textureSource: true });
  }
}

/**
 * 根据屏幕点集计算 bounds 并加入 padding；无点时返回调用方传入的兜底区域。
 */
export function screenBoundsFromPoints(
  points: readonly PixiScreenPoint[],
  padding: number,
  fallback: PixiScreenBounds = { x: 0, y: 0, width: 0, height: 0 }
): PixiScreenBounds {
  if (points.length === 0) {
    return fallback;
  }
  const first = points[0];
  if (!first) {
    return fallback;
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
 * 归一化交互 bounds，确保细线、单点或极小文字仍有稳定命中区域。
 */
export function normalizeScreenBounds(bounds: PixiScreenBounds, minSize = 10): PixiScreenBounds {
  const width = Math.max(bounds.width, minSize);
  const height = Math.max(bounds.height, minSize);
  return {
    x: bounds.x - (width - bounds.width) / 2,
    y: bounds.y - (height - bounds.height) / 2,
    width,
    height
  };
}
