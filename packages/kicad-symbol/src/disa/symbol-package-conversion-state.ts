import type {
  FillStyle,
  KicadAt,
  KicadPoint,
  PinIR,
  StrokeStyle,
  SymbolIR,
  SymbolUnitIR,
  TextEffects
} from '../index.js';
import type {
  DisaArc2D,
  DisaCircle2D,
  DisaElectricalType,
  DisaFontAlign,
  DisaFontDefinition,
  DisaLineSegment2D,
  DisaPin,
  DisaPoint2D,
  DisaPolycurve2D,
  DisaRectangle,
  DisaSymbol,
  DisaSymbolAttribute,
  DisaSymbolPackageJson,
  DisaSymbolPackageJsonOptions,
  DisaSymbolPackageWarning,
  DisaSymbolShape,
  DisaSymbolSubPart,
  DisaSymbolText,
  DisaText2D
} from './symbol-package-types.js';

export interface BuildState {
  readonly ids: DisaIdFactory;
  readonly lineSegments: DisaLineSegment2D[];
  readonly arcs: DisaArc2D[];
  readonly polycurves: DisaPolycurve2D[];
  readonly rectangles: DisaRectangle[];
  readonly circles: DisaCircle2D[];
  readonly fonts: DisaFontDefinition[];
  readonly texts: DisaText2D[];
  readonly symbols: DisaSymbol[];
  readonly attributes: DisaSymbolAttribute[];
  readonly shapes: DisaSymbolShape[];
  readonly symbolTexts: DisaSymbolText[];
  readonly pins: DisaPin[];
  readonly options: Required<Pick<DisaSymbolPackageJsonOptions, 'bezierToleranceMm'>> & DisaSymbolPackageJsonOptions;
  depth: number;
}

export interface GeometryRef {
  readonly id: string;
  readonly kind: 'curve' | 'shape';
}

export interface CircleGeometry {
  readonly center: KicadPoint;
  readonly radius: number;
}

export const DEFAULT_LINE_COLOR = 'A00000FF';
export const DEFAULT_PIN_COLOR = '880000FF';
export const DEFAULT_TEXT_COLOR = '000000FF';
export const DEFAULT_FILL_COLOR = '00000000';
export const DEFAULT_LINE_WIDTH_MM = 0.254;
export const DEFAULT_FONT_SIZE_MM = 1.27;
export const DEFAULT_PIN_TEXT_SIZE_MM = 1.016;
export const DEFAULT_PIN_NAME_OFFSET_MM = 0.508;
const DEFAULT_BEZIER_TOLERANCE_MM = 0.01;

export function createBuildState(options: DisaSymbolPackageJsonOptions): BuildState {
  return {
    ids: new DisaIdFactory(),
    lineSegments: [],
    arcs: [],
    polycurves: [],
    rectangles: [],
    circles: [],
    fonts: [],
    texts: [],
    symbols: [],
    attributes: [],
    shapes: [],
    symbolTexts: [],
    pins: [],
    options: {
      ...options,
      bezierToleranceMm: options.bezierToleranceMm ?? DEFAULT_BEZIER_TOLERANCE_MM
    },
    depth: 1
  };
}

export function createPackageJson(state: BuildState): DisaSymbolPackageJson {
  return {
    ...(state.lineSegments.length > 0 ? { LineSegment2D: state.lineSegments } : {}),
    ...(state.arcs.length > 0 ? { Arc2D: state.arcs } : {}),
    ...(state.polycurves.length > 0 ? { Polycurve2D: state.polycurves } : {}),
    ...(state.rectangles.length > 0 ? { Rectangle: state.rectangles } : {}),
    ...(state.circles.length > 0 ? { Circle2D: state.circles } : {}),
    ...(state.fonts.length > 0 ? { FontDefinition: state.fonts } : {}),
    ...(state.texts.length > 0 ? { Text2D: state.texts } : {}),
    ...(state.symbols.length > 0 ? { Symbol: state.symbols } : {}),
    ...(state.attributes.length > 0 ? { SymbolAttribute: state.attributes } : {}),
    ...(state.shapes.length > 0 ? { SymbolShape: state.shapes } : {}),
    ...(state.symbolTexts.length > 0 ? { SymbolText: state.symbolTexts } : {}),
    ...(state.pins.length > 0 ? { Pin: state.pins } : {})
  };
}

export function pinTextAt(pin: PinIR, symbol: SymbolIR, kind: 'name' | 'number'): KicadAt {
  const start = pin.at ?? { x: 0, y: 0, rotation: 0 };
  const length = pin.length ?? 0;
  const end = pinEndPoint(start, length);
  if (kind === 'number') {
    return {
      x: (start.x + end.x) / 2,
      y: (start.y + end.y) / 2,
      rotation: start.rotation
    };
  }

  const direction = normalizeVector({
    x: end.x - start.x,
    y: end.y - start.y
  });
  const offset = Math.max(0, symbol.pinNames?.offset ?? DEFAULT_PIN_NAME_OFFSET_MM);
  return {
    x: end.x + direction.x * offset,
    y: end.y + direction.y * offset,
    rotation: start.rotation
  };
}

function pinEndPoint(at: KicadAt, length: number): KicadPoint {
  const radians = degreesToRadians(at.rotation);
  return {
    x: at.x + Math.cos(radians) * length,
    y: at.y + Math.sin(radians) * length
  };
}

function normalizeVector(vector: KicadPoint): KicadPoint {
  const length = Math.hypot(vector.x, vector.y);
  if (length === 0) {
    return { x: 0, y: 0 };
  }
  return {
    x: vector.x / length,
    y: vector.y / length
  };
}

export function pinNameAlign(pin: PinIR): DisaFontAlign {
  const rotation = normalizeDegrees(pin.at?.rotation ?? 0);
  if (rotation === 0) {
    return 'CenterLeft';
  }
  if (rotation === 180) {
    return 'CenterRight';
  }
  if (rotation === 90) {
    return 'BottomCenter';
  }
  if (rotation === 270) {
    return 'TopCenter';
  }
  return 'Center';
}

export function pinNumberAlign(pin: PinIR): DisaFontAlign {
  const rotation = normalizeDegrees(pin.at?.rotation ?? 0);
  if (rotation === 90) {
    return 'TopCenter';
  }
  if (rotation === 270) {
    return 'BottomCenter';
  }
  return 'Center';
}

export function isPinNameVisible(pin: PinIR, symbol: SymbolIR): boolean {
  return pin.name !== undefined && symbol.pinNames?.hidden !== true && !isHiddenText(pin.nameEffects);
}

export function isPinNumberVisible(pin: PinIR, symbol: SymbolIR): boolean {
  return pin.number !== undefined && symbol.pinNumbers?.hidden !== true && !isHiddenText(pin.numberEffects);
}

export function mapElectricalType(type: string): DisaElectricalType {
  switch (type) {
    case 'input':
      return 'Input';
    case 'output':
      return 'Output';
    case 'bidirectional':
      return 'Bidirectional';
    case 'tri_state':
      return 'ThreeState';
    case 'passive':
      return 'Passive';
    case 'power_in':
    case 'power_out':
      return 'Power';
    case 'open_collector':
      return 'OpenCollector';
    default:
      return 'Undefined';
  }
}

export function inferSymbolPurpose(symbol: SymbolIR): DisaSymbol['Purpose'] {
  const pins = symbol.units.flatMap((unit) => unit.pins);
  if (
    pins.length === 1 &&
    (pins[0]?.electricalType === 'power_in' || pins[0]?.electricalType === 'power_out') &&
    (pins[0]?.length ?? 0) === 0
  ) {
    return 'Netflag';
  }
  return 'Component';
}

export function normalizeSubPartName(unit: SymbolUnitIR, index: number): string {
  const suffix = unit.name.match(/_(\d+)_(\d+)$/u);
  if (suffix?.[1] && suffix[1] !== '0') {
    return suffix[1];
  }
  return unit.name || String(index + 1);
}

export function fillType(fill: FillStyle | undefined): string {
  return fill?.type ?? 'none';
}

export function textColor(effects: TextEffects | undefined): string {
  return colorFromKiCad(undefined, effects?.hidden === true ? DEFAULT_FILL_COLOR : DEFAULT_TEXT_COLOR);
}

export function colorFromKiCad(color: readonly number[] | undefined, fallback: string): string {
  if (!color || color.length < 3) {
    return fallback;
  }

  const [red = 0, green = 0, blue = 0] = color;
  const alpha = color[3] === undefined ? 255 : color[3] > 1 ? color[3] : color[3] * 255;
  return [red, green, blue, alpha]
    .map((value) => clamp(Math.round(value), 0, 255).toString(16).padStart(2, '0').toUpperCase())
    .join('');
}

export function lineWidthMm(stroke: StrokeStyle | undefined): number {
  if (stroke?.type === 'none') {
    return 0;
  }
  return roundMm(stroke?.width && stroke.width > 0 ? stroke.width : DEFAULT_LINE_WIDTH_MM);
}

export function fontSizeMm(effects: TextEffects | undefined, fallback: number): number {
  const size = effects?.font?.size?.y ?? effects?.font?.size?.x ?? fallback;
  return roundMm(size > 0 ? size : fallback);
}

export function alignFromTextEffects(effects: TextEffects | undefined): DisaFontAlign {
  const justify = effects?.justify ?? [];
  const hasLeft = justify.includes('left');
  const hasRight = justify.includes('right');
  const hasTop = justify.includes('top');
  const hasBottom = justify.includes('bottom');

  if (hasBottom && hasLeft) {
    return 'BottomLeft';
  }
  if (hasTop) {
    return 'TopCenter';
  }
  if (hasBottom) {
    return 'BottomCenter';
  }
  if (hasLeft) {
    return 'CenterLeft';
  }
  if (hasRight) {
    return 'CenterRight';
  }
  return 'Center';
}

export function isHiddenText(effects: TextEffects | undefined): boolean {
  return effects?.hidden === true;
}

export function nextDepth(state: BuildState): number {
  const value = state.depth;
  state.depth += 1;
  return value;
}

export function warn(state: BuildState, warning: DisaSymbolPackageWarning): void {
  state.options.onWarning?.(warning);
}

export function toDisaPoint(point: KicadPoint): DisaPoint2D {
  return {
    X: roundMm(point.x),
    Y: roundMm(point.y)
  };
}

export function roundMm(value: number): number {
  return roundFinite(value, 4);
}

export function roundAngle(value: number): number {
  const normalized = Object.is(value, -0) ? 0 : value;
  return roundFinite(normalized, 12);
}

export function degreesToRadians(degrees: number): number {
  return roundAngle((degrees * Math.PI) / 180);
}

export function normalizeDegrees(degrees: number): number {
  const rounded = Math.round(degrees);
  return ((rounded % 360) + 360) % 360;
}

function roundFinite(value: number, digits: number): number {
  if (!Number.isFinite(value)) {
    throw new Error(`DISA SymbolPackage 导出遇到非有限数值：${String(value)}`);
  }
  const rounded = Number(value.toFixed(digits));
  return Object.is(rounded, -0) ? 0 : rounded;
}

export function clamp(value: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, value));
}

class DisaIdFactory {
  private value = 1;

  next(): string {
    const id = `g${this.value}`;
    this.value += 1;
    return id;
  }
}
