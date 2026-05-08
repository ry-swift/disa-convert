import type {
  CircleAst,
  EditableSymbolElementRef,
  GraphicItemIR,
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint,
  PinIR,
  PropertyIR,
  RectangleAst,
  SymbolIR,
  SymbolLibraryIR
} from '../../kicad/index.js';
import { addBoundsBox, addBoundsPoint, addBoundsPoints, createBoundsAccumulator, finalizeBounds } from './bounds.js';

export interface SymbolGraphicLayoutItem {
  readonly ref: Extract<EditableSymbolElementRef, { readonly kind: 'graphic' }>;
  readonly graphic: GraphicItemIR;
}

export interface SymbolPinLayoutItem {
  readonly ref: Extract<EditableSymbolElementRef, { readonly kind: 'pin' }>;
  readonly pin: PinIR;
}

export interface SymbolPropertyLayoutItem {
  readonly ref: Extract<EditableSymbolElementRef, { readonly kind: 'property' }>;
  readonly property: PropertyIR;
}

export interface SymbolRenderLayout {
  readonly symbol: SymbolIR;
  readonly graphics: readonly SymbolGraphicLayoutItem[];
  readonly pins: readonly SymbolPinLayoutItem[];
  readonly labels: readonly SymbolPropertyLayoutItem[];
  readonly bounds: {
    readonly minX: number;
    readonly minY: number;
    readonly maxX: number;
    readonly maxY: number;
  };
}

export interface PinNumberPlacement {
  readonly x: number;
  readonly y: number;
  readonly anchor: {
    readonly x: number;
    readonly y: number;
  };
  readonly rotation: number;
}

export interface PinNamePlacement {
  readonly x: number;
  readonly y: number;
  readonly anchor: {
    readonly x: number;
    readonly y: number;
  };
  readonly rotation: number;
}

const DEFAULT_PIN_NUMBER_TEXT_SIZE_MM = 1.27;
export const DEFAULT_PIN_NAME_OFFSET_MM = 0.508;
const KICAD_PIN_NUMBER_VISUAL_CLEARANCE_RATIO = 0.3287401575;

// IR -> renderer layout：
// 这一层只整理渲染输入，把当前 symbol 的 unit 图元、pin 和可显示属性汇总出来，
// 并计算后续 viewport 变换所需的 KiCad 世界坐标边界；它不修改 IR，也不创建 PixiJS 对象。
/**
 * 从符号库 IR 创建 renderer 无关的符号布局。
 *
 * @param library 当前 Web 端符号库 IR，至少需要包含一个 symbol。
 * @returns 当前符号的图元、pin、属性 label 和 KiCad mm 边界。
 * @throws Error 当符号库为空时抛出，避免 renderer 继续绘制空业务模型。
 */
export function createSymbolLayout(library: SymbolLibraryIR): SymbolRenderLayout {
  const symbol = library.symbols[0];
  if (!symbol) {
    throw new Error('Symbol IR library is empty');
  }

  const graphics: SymbolGraphicLayoutItem[] = [];
  const pins: SymbolPinLayoutItem[] = [];
  const labels: SymbolPropertyLayoutItem[] = [];
  const bounds = createBoundsAccumulator();

  for (const unit of symbol.units) {
    for (const graphic of unit.graphics) {
      graphics.push({
        ref: { kind: 'graphic', id: graphic.id },
        graphic
      });
      collectGraphicBounds(bounds, graphic.ast);
    }

    for (const pin of unit.pins) {
      pins.push({
        ref: { kind: 'pin', id: pin.id },
        pin
      });
      collectPinBounds(bounds, pin);
    }
  }

  for (const property of symbol.properties) {
    labels.push({
      ref: { kind: 'property', id: property.id },
      property
    });
    addBoundsPoint(bounds, property.at);
  }

  return {
    symbol,
    graphics,
    pins,
    labels,
    bounds: finalizeBounds(bounds, { minX: -10, minY: -10, maxX: 10, maxY: 10 })
  };
}

/**
 * 将单个 KiCad 图元纳入符号世界坐标 bounds。
 */
function collectGraphicBounds(
  bounds: ReturnType<typeof createBoundsAccumulator>,
  item: KicadGraphicItemAst
): void {
  switch (item.kind) {
    case 'rectangle':
      addBoundsBox(bounds, item.start, item.end);
      break;
    case 'polyline':
    case 'bezier':
      addBoundsPoints(bounds, item.points);
      break;
    case 'circle':
      collectCircleBounds(bounds, item);
      break;
    case 'arc':
      addBoundsPoint(bounds, item.start);
      addBoundsPoint(bounds, item.mid);
      addBoundsPoint(bounds, item.end);
      break;
    case 'text':
      addBoundsPoint(bounds, item.at);
      break;
  }
}

/**
 * 将 pin 连接点和末端纳入符号世界坐标 bounds。
 */
function collectPinBounds(bounds: ReturnType<typeof createBoundsAccumulator>, pin: PinIR): void {
  addBoundsPoint(bounds, pin.at);
  if (pin.at && pin.length !== undefined) {
    addBoundsPoint(bounds, pinEndPoint(pin.at, pin.length));
  }
}

// KiCad pin 的 `at` 是连接点，`length` 沿旋转方向延伸；这里统一计算 pin 的另一端，
// 避免各个 renderer 自己重复实现而产生细微差异。
/**
 * 计算 pin 线段末端，输入输出都保持 KiCad 符号 mm 坐标。
 */
export function pinEndPoint(at: KicadAt, length: number): KicadPoint {
  const radians = (at.rotation * Math.PI) / 180;
  return {
    x: at.x + Math.cos(radians) * length,
    y: at.y + Math.sin(radians) * length
  };
}

/**
 * 计算 pin number 相对 pin 线的 KiCad 视觉位置和锚点。
 */
export function pinNumberPlacement(
  start: KicadPoint,
  end: KicadPoint,
  scale: number,
  textSizeMm = DEFAULT_PIN_NUMBER_TEXT_SIZE_MM
): PinNumberPlacement {
  const midpoint = {
    x: (start.x + end.x) / 2,
    y: (start.y + end.y) / 2
  };
  const lineClearance = pinNumberLineClearanceMm(textSizeMm) * scale;

  const horizontalPin = Math.abs(start.x - end.x) >= Math.abs(start.y - end.y);
  if (horizontalPin) {
    return {
      x: midpoint.x,
      y: midpoint.y - lineClearance,
      anchor: { x: 0.5, y: 1 },
      rotation: 0
    };
  }

  return {
    x: midpoint.x - lineClearance,
    y: midpoint.y,
    anchor: { x: 0.5, y: 1 },
    rotation: -90
  };
}

/**
 * 根据 pin number 字号推导其到 pin 线的可视间距。
 */
export function pinNumberLineClearanceMm(textSizeMm = DEFAULT_PIN_NUMBER_TEXT_SIZE_MM): number {
  const normalizedTextSize = Number.isFinite(textSizeMm) && textSizeMm > 0
    ? textSizeMm
    : DEFAULT_PIN_NUMBER_TEXT_SIZE_MM;

  // `.kicad_sym` 没有独立的 pin number offset 字段，KiCad 10 会根据 number effects 的字号
  // 推导编号到 pin 线的可视距离。该比例来自本项目样例源文件用 KiCad CLI 10.0.1 导出的
  // `TLP250_unit1.svg`：1.27mm 编号字号对应约 0.4175mm 的编号下边缘到 pin 线距离。
  return normalizedTextSize * KICAD_PIN_NUMBER_VISUAL_CLEARANCE_RATIO;
}

/**
 * 计算 pin name 位于 pin 外端的放置点、锚点和文字旋转。
 */
export function pinNamePlacement(
  start: KicadPoint,
  end: KicadPoint,
  scale: number,
  offsetMm = DEFAULT_PIN_NAME_OFFSET_MM
): PinNamePlacement {
  const vector = normalizeVector({
    x: end.x - start.x,
    y: end.y - start.y
  });
  const offset = normalizedPositiveNumber(offsetMm, DEFAULT_PIN_NAME_OFFSET_MM) * scale;
  const x = end.x + vector.x * offset;
  const y = end.y + vector.y * offset;
  const horizontalPin = Math.abs(vector.x) >= Math.abs(vector.y);

  if (horizontalPin) {
    return {
      x,
      y,
      anchor: { x: vector.x >= 0 ? 0 : 1, y: 0.5 },
      rotation: 0
    };
  }

  // KiCad 对垂直 pin 的名称使用 -90 度可读方向；向上延伸的 pin 从锚点开始排版，
  // 向下延伸的 pin 以锚点结束排版，避免文字压到符号外侧。
  return {
    x,
    y,
    anchor: { x: vector.y < 0 ? 0 : 1, y: 0.5 },
    rotation: -90
  };
}

/**
 * 规范化正数配置，非法值退回到调用方给出的默认值。
 */
function normalizedPositiveNumber(value: number | undefined, fallback: number): number {
  return typeof value === 'number' && Number.isFinite(value) && value > 0 ? value : fallback;
}

/**
 * 将二维向量归一化，零向量按向右方向兜底。
 */
function normalizeVector(vector: KicadPoint): KicadPoint {
  const length = Math.hypot(vector.x, vector.y);
  if (length === 0) {
    return { x: 1, y: 0 };
  }
  return {
    x: vector.x / length,
    y: vector.y / length
  };
}

/**
 * 将圆形的外接边界点加入 bounds 点集。
 */
function collectCircleBounds(bounds: ReturnType<typeof createBoundsAccumulator>, circle: CircleAst): void {
  if (!circle.center || circle.radius === undefined) {
    return;
  }
  addBoundsPoint(bounds, { x: circle.center.x - circle.radius, y: circle.center.y - circle.radius });
  addBoundsPoint(bounds, { x: circle.center.x + circle.radius, y: circle.center.y + circle.radius });
}

/**
 * 将 KiCad rectangle 的 start/end 规整为 x/y/width/height。
 */
export function rectangleCorners(rectangle: RectangleAst): { x: number; y: number; width: number; height: number } | undefined {
  if (!rectangle.start || !rectangle.end) {
    return undefined;
  }

  const x = Math.min(rectangle.start.x, rectangle.end.x);
  const y = Math.min(rectangle.start.y, rectangle.end.y);
  return {
    x,
    y,
    width: Math.abs(rectangle.end.x - rectangle.start.x),
    height: Math.abs(rectangle.end.y - rectangle.start.y)
  };
}
