export interface PixiPointLike {
  readonly x: number;
  readonly y: number;
}

export interface KiCadFillStyleOptions {
  readonly transparentFallback: number;
  readonly outlineFallback: number;
  readonly fillFallback: number;
}

/**
 * 创建 PixiJS 圆角线条样式对象。
 */
export function createRoundedStrokeStyle(color: number, width: number, alpha = 1) {
  return {
    color,
    width,
    alpha,
    cap: 'round' as const,
    join: 'round' as const
  };
}

/**
 * 创建 PixiJS 填充样式，兼容 KiCad none/outline/background 语义。
 */
export function createKiCadFillStyle(
  type: string | undefined,
  color: readonly number[] | undefined,
  options: KiCadFillStyleOptions
) {
  if (type === 'none') {
    return { color: options.transparentFallback, alpha: 0 };
  }
  if (type === 'outline') {
    return {
      color: colorFromKiCad(color, options.outlineFallback),
      alpha: alphaFromKiCad(color, 1)
    };
  }
  return {
    color: colorFromKiCad(color, options.fillFallback),
    alpha: alphaFromKiCad(color, 1)
  };
}

/**
 * 将 KiCad RGB(A) 数组转换为 PixiJS 数值颜色。
 */
export function colorFromKiCad(color: readonly number[] | undefined, fallback: number): number {
  if (!color || color.length < 3 || alphaFromKiCad(color, 1) === 0) {
    return fallback;
  }
  const [red = 0, green = 0, blue = 0] = color;
  return (clampColor(red) << 16) + (clampColor(green) << 8) + clampColor(blue);
}

/**
 * 将 KiCad mm 线宽转换为 PixiJS 屏幕像素线宽。
 */
export function kicadStrokeWidthPx(
  width: number | undefined,
  scale: number,
  fallbackMm: number,
  minPx = 0
): number {
  const kicadWidth = width === undefined || width === 0 ? fallbackMm : width;
  return Math.max(Math.max(kicadWidth, 0) * scale, minPx);
}

/**
 * 解析 KiCad alpha，兼容 0..1 与 0..255 两种范围。
 */
export function alphaFromKiCad(color: readonly number[] | undefined, fallback: number): number {
  const alpha = color?.[3];
  if (alpha === undefined) {
    return fallback;
  }
  if (alpha > 1) {
    return Math.max(0, Math.min(1, alpha / 255));
  }
  return Math.max(0, Math.min(1, alpha));
}

/**
 * 通过三点计算圆心和半径，三点近似共线时返回 undefined。
 */
export function circleFromThreePoints(
  first: PixiPointLike,
  second: PixiPointLike,
  third: PixiPointLike
): { readonly x: number; readonly y: number; readonly radius: number } | undefined {
  const determinant =
    2 *
    (first.x * (second.y - third.y) +
      second.x * (third.y - first.y) +
      third.x * (first.y - second.y));
  if (Math.abs(determinant) < 1e-6) {
    return undefined;
  }

  const firstSquare = first.x * first.x + first.y * first.y;
  const secondSquare = second.x * second.x + second.y * second.y;
  const thirdSquare = third.x * third.x + third.y * third.y;
  const x =
    (firstSquare * (second.y - third.y) +
      secondSquare * (third.y - first.y) +
      thirdSquare * (first.y - second.y)) /
    determinant;
  const y =
    (firstSquare * (third.x - second.x) +
      secondSquare * (first.x - third.x) +
      thirdSquare * (second.x - first.x)) /
    determinant;
  return {
    x,
    y,
    radius: Math.hypot(first.x - x, first.y - y)
  };
}

/**
 * 判断 middle 是否位于 start 到 end 的逆时针角度区间内。
 */
export function angleBetweenCounterclockwise(start: number, middle: number, end: number): boolean {
  return normalizeAngle(middle - start) <= normalizeAngle(end - start);
}

function clampColor(value: number): number {
  return Math.max(0, Math.min(255, Math.round(value)));
}

function normalizeAngle(angle: number): number {
  const twoPi = Math.PI * 2;
  return ((angle % twoPi) + twoPi) % twoPi;
}
