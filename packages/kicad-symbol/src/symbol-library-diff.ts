import type {
  GraphicItemIR,
  KicadAt,
  KicadPoint,
  PinDisplayOptions,
  PinIR,
  PropertyIR,
  StrokeStyle,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR,
  TextEffects
} from './types.js';

export interface SymbolLibrarySemanticSnapshot {
  readonly version?: number;
  readonly generator?: string;
  readonly generatorVersion?: string;
  readonly symbols: readonly SymbolSemanticSnapshot[];
}

export interface SymbolSemanticSnapshot {
  readonly name: string;
  readonly extends?: string;
  readonly pinNames?: PinDisplayOptionsSnapshot;
  readonly pinNumbers?: PinDisplayOptionsSnapshot;
  readonly properties: readonly PropertySemanticSnapshot[];
  readonly units: readonly UnitSemanticSnapshot[];
}

export interface PinDisplayOptionsSnapshot {
  readonly hidden?: boolean;
  readonly offset?: number;
}

export interface PropertySemanticSnapshot {
  readonly key: string;
  readonly value: string;
  readonly at?: KicadAtSnapshot;
  readonly hidden?: boolean;
  readonly effects?: TextEffectsSnapshot;
}

export interface UnitSemanticSnapshot {
  readonly name: string;
  readonly graphics: readonly GraphicSemanticSnapshot[];
  readonly pins: readonly PinSemanticSnapshot[];
}

export interface GraphicSemanticSnapshot {
  readonly kind: string;
  readonly geometry: unknown;
  readonly stroke?: StrokeSnapshot;
  readonly fill?: unknown;
  readonly effects?: TextEffectsSnapshot;
}

export interface PinSemanticSnapshot {
  readonly electricalType: string;
  readonly graphicStyle: string;
  readonly at?: KicadAtSnapshot;
  readonly length?: number;
  readonly hidden?: boolean;
  readonly name?: string;
  readonly number?: string;
  readonly nameEffects?: TextEffectsSnapshot;
  readonly numberEffects?: TextEffectsSnapshot;
}

export interface KicadPointSnapshot {
  readonly x: number;
  readonly y: number;
}

export interface KicadAtSnapshot extends KicadPointSnapshot {
  readonly rotation: number;
}

export interface StrokeSnapshot {
  readonly width?: number;
  readonly type?: string;
  readonly color?: readonly number[];
}

export interface TextEffectsSnapshot {
  readonly font?: {
    readonly size?: KicadPointSnapshot;
    readonly bold?: boolean;
    readonly italic?: boolean;
    readonly face?: string;
  };
  readonly justify?: readonly string[];
  readonly hidden?: boolean;
}

export interface SymbolLibrarySemanticChange {
  readonly path: string;
  readonly before: unknown;
  readonly after: unknown;
}

export interface SymbolLibrarySemanticDiff {
  readonly changes: readonly SymbolLibrarySemanticChange[];
}

/**
 * 生成稳定语义快照，只保留当前支持互转的 Symbol IR 字段。
 */
export function createSymbolLibrarySemanticSnapshot(ir: SymbolLibraryIR): SymbolLibrarySemanticSnapshot {
  return omitEmpty<SymbolLibrarySemanticSnapshot>({
    version: ir.version,
    generator: ir.generator,
    generatorVersion: ir.generatorVersion,
    symbols: ir.symbols.map(symbolSnapshot)
  });
}

/**
 * 比较两个 SymbolLibraryIR 的受支持语义字段，忽略 ID 和 CST/source 内部信息。
 */
export function diffSymbolLibrarySemantics(
  before: SymbolLibraryIR,
  after: SymbolLibraryIR
): SymbolLibrarySemanticDiff {
  const beforeSnapshot = createSymbolLibrarySemanticSnapshot(before);
  const afterSnapshot = createSymbolLibrarySemanticSnapshot(after);
  return {
    changes: diffValues('$', beforeSnapshot, afterSnapshot)
  };
}

function symbolSnapshot(symbol: SymbolIR): SymbolSemanticSnapshot {
  return omitEmpty<SymbolSemanticSnapshot>({
    name: symbol.name,
    extends: symbol.extends,
    pinNames: pinDisplaySnapshot(symbol.pinNames),
    pinNumbers: pinDisplaySnapshot(symbol.pinNumbers),
    properties: symbol.properties.map(propertySnapshot),
    units: symbol.units.map(unitSnapshot)
  });
}

function pinDisplaySnapshot(options: PinDisplayOptions | undefined): PinDisplayOptionsSnapshot | undefined {
  if (!options) {
    return undefined;
  }
  return omitEmpty<PinDisplayOptionsSnapshot>({
    hidden: options.hidden,
    offset: roundNumber(options.offset)
  });
}

function propertySnapshot(property: PropertyIR): PropertySemanticSnapshot {
  return omitEmpty<PropertySemanticSnapshot>({
    key: property.key,
    value: property.value,
    at: atSnapshot(property.at),
    hidden: property.hidden,
    effects: textEffectsSnapshot(property.effects)
  });
}

function unitSnapshot(unit: SymbolUnitIR): UnitSemanticSnapshot {
  return {
    name: unit.name,
    graphics: unit.graphics.map(graphicSnapshot),
    pins: unit.pins.map(pinSnapshot)
  };
}

function graphicSnapshot(graphic: GraphicItemIR): GraphicSemanticSnapshot {
  const ast = graphic.ast;
  return omitEmpty<GraphicSemanticSnapshot>({
    kind: ast.kind,
    geometry: graphicGeometrySnapshot(ast),
    stroke: strokeSnapshot(ast.stroke),
    fill: ast.fill === undefined
      ? undefined
      : omitEmpty<Record<string, unknown>>({
        type: ast.fill.type,
        color: ast.fill.color
      }),
    effects: textEffectsSnapshot(ast.effects)
  });
}

function graphicGeometrySnapshot(ast: GraphicItemIR['ast']): unknown {
  switch (ast.kind) {
    case 'rectangle':
      return omitEmpty<Record<string, unknown>>({ start: pointSnapshot(ast.start), end: pointSnapshot(ast.end) });
    case 'polyline':
    case 'bezier':
      return { points: ast.points.map(pointSnapshot) };
    case 'circle':
      return omitEmpty<Record<string, unknown>>({ center: pointSnapshot(ast.center), radius: roundNumber(ast.radius) });
    case 'arc':
      return omitEmpty<Record<string, unknown>>({
        start: pointSnapshot(ast.start),
        mid: pointSnapshot(ast.mid),
        end: pointSnapshot(ast.end)
      });
    case 'text':
      return omitEmpty<Record<string, unknown>>({ value: ast.value, at: atSnapshot(ast.at) });
  }
}

function pinSnapshot(pin: PinIR): PinSemanticSnapshot {
  return omitEmpty<PinSemanticSnapshot>({
    electricalType: pin.electricalType,
    graphicStyle: pin.graphicStyle,
    at: atSnapshot(pin.at),
    length: roundNumber(pin.length),
    hidden: pin.hidden,
    name: pin.name,
    number: pin.number,
    nameEffects: textEffectsSnapshot(pin.nameEffects),
    numberEffects: textEffectsSnapshot(pin.numberEffects)
  });
}

function strokeSnapshot(stroke: StrokeStyle | undefined): StrokeSnapshot | undefined {
  if (!stroke) {
    return undefined;
  }
  return omitEmpty<StrokeSnapshot>({
    width: roundNumber(stroke.width),
    type: stroke.type,
    color: stroke.color
  });
}

function textEffectsSnapshot(effects: TextEffects | undefined): TextEffectsSnapshot | undefined {
  if (!effects) {
    return undefined;
  }
  return omitEmpty<TextEffectsSnapshot>({
    font: effects.font === undefined
      ? undefined
      : omitEmpty<NonNullable<TextEffectsSnapshot['font']>>({
        size: pointSnapshot(effects.font.size),
        bold: effects.font.bold,
        italic: effects.font.italic,
        face: effects.font.face
      }),
    justify: effects.justify,
    hidden: effects.hidden
  });
}

function atSnapshot(at: KicadAt | undefined): KicadAtSnapshot | undefined {
  if (!at) {
    return undefined;
  }
  return {
    x: roundNumber(at.x) ?? 0,
    y: roundNumber(at.y) ?? 0,
    rotation: roundNumber(at.rotation) ?? 0
  };
}

function pointSnapshot(point: KicadPoint | undefined): KicadPointSnapshot | undefined {
  if (!point) {
    return undefined;
  }
  return {
    x: roundNumber(point.x) ?? 0,
    y: roundNumber(point.y) ?? 0
  };
}

function diffValues(path: string, before: unknown, after: unknown): SymbolLibrarySemanticChange[] {
  if (stableStringify(before) === stableStringify(after)) {
    return [];
  }

  if (isPlainObject(before) && isPlainObject(after)) {
    const keys = [...new Set([...Object.keys(before), ...Object.keys(after)])].sort();
    return keys.flatMap((key) => diffValues(`${path}.${key}`, before[key], after[key]));
  }

  if (Array.isArray(before) && Array.isArray(after)) {
    const length = Math.max(before.length, after.length);
    return Array.from({ length }, (_, index) => diffValues(`${path}[${index}]`, before[index], after[index])).flat();
  }

  return [{ path, before, after }];
}

function isPlainObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function omitEmpty<T extends object>(value: Record<string, unknown>): T {
  const entries = Object.entries(value).filter(([, entryValue]) => entryValue !== undefined);
  return Object.fromEntries(entries) as T;
}

function roundNumber(value: number | undefined): number | undefined {
  if (value === undefined || !Number.isFinite(value)) {
    return undefined;
  }
  const rounded = Math.round(value * 10000) / 10000;
  return Object.is(rounded, -0) ? 0 : rounded;
}

function stableStringify(value: unknown): string {
  return JSON.stringify(value);
}
