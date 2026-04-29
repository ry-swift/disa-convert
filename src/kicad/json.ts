import { withOptional } from './cst-utils.js';
import type {
  FillStyle,
  GraphicItemIR,
  KicadAt,
  KicadGraphicItemAst,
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

// JSON 根对象：用于 Web 端保存和下载当前符号库 IR 快照，不等同于 KiCad 官方文件格式。
export interface SymbolLibraryJson {
  readonly version?: number;
  readonly generator?: string;
  readonly generatorVersion?: string;
  readonly symbols: readonly SymbolJson[];
}

// 符号 JSON 保留稳定 id，便于后续 Web 编辑器在导出快照中定位同一业务对象。
export interface SymbolJson {
  readonly id: string;
  readonly name: string;
  readonly extends?: string;
  readonly properties: readonly PropertyJson[];
  readonly units: readonly SymbolUnitJson[];
  readonly pinNames?: PinDisplayOptionsJson;
  readonly pinNumbers?: PinDisplayOptionsJson;
}

// pin 名称/编号显示选项只保留当前业务可消费字段，未知 KiCad 扩展不写入 JSON 快照。
export interface PinDisplayOptionsJson {
  readonly hidden?: boolean;
  readonly offset?: number;
}

// 属性 JSON 覆盖 Inspector 可编辑字段和文本效果，避免暴露原始 CST 节点。
export interface PropertyJson {
  readonly id: string;
  readonly key: string;
  readonly value: string;
  readonly at?: KicadAtJson;
  readonly hidden?: boolean;
  readonly effects?: TextEffectsJson;
}

// unit 是图元与 pin 的组织边界，对应 renderer 和编辑命令的主要遍历单元。
export interface SymbolUnitJson {
  readonly id: string;
  readonly name: string;
  readonly graphics: readonly GraphicJson[];
  readonly pins: readonly PinJson[];
}

// 图元 JSON 使用 discriminated union 保留几何类型差异，调用方可按 kind 做穷尽处理。
export type GraphicJson =
  | RectangleGraphicJson
  | PolylineGraphicJson
  | CircleGraphicJson
  | ArcGraphicJson
  | BezierGraphicJson
  | TextGraphicJson;

interface BaseGraphicJson {
  readonly id: string;
  readonly kind: KicadGraphicItemAst['kind'];
  readonly stroke?: StrokeStyleJson;
  readonly fill?: FillStyleJson;
  readonly effects?: TextEffectsJson;
}

export interface RectangleGraphicJson extends BaseGraphicJson {
  readonly kind: 'rectangle';
  readonly start?: KicadPointJson;
  readonly end?: KicadPointJson;
}

export interface PolylineGraphicJson extends BaseGraphicJson {
  readonly kind: 'polyline';
  readonly points: readonly KicadPointJson[];
}

export interface CircleGraphicJson extends BaseGraphicJson {
  readonly kind: 'circle';
  readonly center?: KicadPointJson;
  readonly radius?: number;
}

export interface ArcGraphicJson extends BaseGraphicJson {
  readonly kind: 'arc';
  readonly start?: KicadPointJson;
  readonly mid?: KicadPointJson;
  readonly end?: KicadPointJson;
}

export interface BezierGraphicJson extends BaseGraphicJson {
  readonly kind: 'bezier';
  readonly points: readonly KicadPointJson[];
}

export interface TextGraphicJson extends BaseGraphicJson {
  readonly kind: 'text';
  readonly value: string;
  readonly at?: KicadAtJson;
}

// pin JSON 保留 KiCad pin 的电气类型、图形样式、坐标和可编辑文本字段。
export interface PinJson {
  readonly id: string;
  readonly electricalType: string;
  readonly graphicStyle: string;
  readonly at?: KicadAtJson;
  readonly length?: number;
  readonly hidden?: boolean;
  readonly name?: string;
  readonly number?: string;
  readonly nameEffects?: TextEffectsJson;
  readonly numberEffects?: TextEffectsJson;
}

// 坐标单位沿用 Symbol IR 的 mm，序列化前统一限制到四位小数。
export interface KicadPointJson {
  readonly x: number;
  readonly y: number;
}

export interface KicadAtJson extends KicadPointJson {
  readonly rotation: number;
}

export interface StrokeStyleJson {
  readonly width?: number;
  readonly type?: string;
  readonly color?: readonly number[];
}

export interface FillStyleJson {
  readonly type?: string;
  readonly color?: readonly number[];
}

export interface TextEffectsJson {
  readonly font?: {
    readonly size?: KicadPointJson;
    readonly bold?: boolean;
    readonly italic?: boolean;
    readonly face?: string;
  };
  readonly justify?: readonly string[];
  readonly hidden?: boolean;
}

// JSON 序列化选项只控制格式化输出，不改变 IR 业务语义。
export interface SymbolLibraryJsonSerializeOptions {
  readonly space?: number;
  readonly trailingNewline?: boolean;
}

// 将 SymbolLibraryIR 转成稳定 JSON 投影：只保留 Web 编辑和渲染需要的业务字段，
// 明确剔除 CST/AST 的 source、sourceText、span、unknownEntries 等解析内部细节。
export function toSymbolLibraryJson(ir: SymbolLibraryIR): SymbolLibraryJson {
  return withOptional({
    version: ir.version,
    generator: ir.generator,
    generatorVersion: ir.generatorVersion,
    symbols: ir.symbols.map(symbolToJson)
  });
}

// 生成可直接下载的 JSON 文本，默认保留末尾换行，便于版本管理和人工 diff。
export function serializeSymbolLibraryJson(
  ir: SymbolLibraryIR,
  options: SymbolLibraryJsonSerializeOptions = {}
): string {
  const content = JSON.stringify(toSymbolLibraryJson(ir), null, options.space ?? 2);
  return options.trailingNewline === false ? content : `${content}\n`;
}

function symbolToJson(symbol: SymbolIR): SymbolJson {
  return withOptional({
    id: symbol.id,
    name: symbol.name,
    extends: symbol.extends,
    properties: symbol.properties.map(propertyToJson),
    units: symbol.units.map(unitToJson),
    pinNames: pinDisplayOptionsToJson(symbol.pinNames),
    pinNumbers: pinDisplayOptionsToJson(symbol.pinNumbers)
  });
}

function pinDisplayOptionsToJson(options: PinDisplayOptions | undefined): PinDisplayOptionsJson | undefined {
  if (!options) {
    return undefined;
  }

  return omitEmpty(withOptional({
    hidden: options.hidden,
    offset: options.offset === undefined ? undefined : roundJsonNumber(options.offset)
  }));
}

function propertyToJson(property: PropertyIR): PropertyJson {
  return withOptional({
    id: property.id,
    key: property.key,
    value: property.value,
    at: atToJson(property.at),
    hidden: property.hidden,
    effects: textEffectsToJson(property.effects)
  });
}

function unitToJson(unit: SymbolUnitIR): SymbolUnitJson {
  return {
    id: unit.id,
    name: unit.name,
    graphics: unit.graphics.map(graphicToJson),
    pins: unit.pins.map(pinToJson)
  };
}

function graphicToJson(graphic: GraphicItemIR): GraphicJson {
  // 图元 IR 当前仍持有 KiCad AST；这里必须按白名单字段重建 JSON，不能扩展复制 ast。
  const base = withOptional({
    id: graphic.id,
    stroke: strokeToJson(graphic.ast.stroke),
    fill: fillToJson(graphic.ast.fill),
    effects: textEffectsToJson(graphic.ast.effects)
  });

  switch (graphic.ast.kind) {
    case 'rectangle':
      return withOptional({
        ...base,
        kind: graphic.ast.kind,
        start: pointToJson(graphic.ast.start),
        end: pointToJson(graphic.ast.end)
      });
    case 'polyline':
      return {
        ...base,
        kind: graphic.ast.kind,
        points: graphic.ast.points.map(requiredPointToJson)
      };
    case 'circle':
      return withOptional({
        ...base,
        kind: graphic.ast.kind,
        center: pointToJson(graphic.ast.center),
        radius: graphic.ast.radius === undefined ? undefined : roundJsonNumber(graphic.ast.radius)
      });
    case 'arc':
      return withOptional({
        ...base,
        kind: graphic.ast.kind,
        start: pointToJson(graphic.ast.start),
        mid: pointToJson(graphic.ast.mid),
        end: pointToJson(graphic.ast.end)
      });
    case 'bezier':
      return {
        ...base,
        kind: graphic.ast.kind,
        points: graphic.ast.points.map(requiredPointToJson)
      };
    case 'text':
      return withOptional({
        ...base,
        kind: graphic.ast.kind,
        value: graphic.ast.value,
        at: atToJson(graphic.ast.at)
      });
  }
}

function pinToJson(pin: PinIR): PinJson {
  return withOptional({
    id: pin.id,
    electricalType: pin.electricalType,
    graphicStyle: pin.graphicStyle,
    at: atToJson(pin.at),
    length: pin.length === undefined ? undefined : roundJsonNumber(pin.length),
    hidden: pin.hidden,
    name: pin.name,
    number: pin.number,
    nameEffects: textEffectsToJson(pin.nameEffects),
    numberEffects: textEffectsToJson(pin.numberEffects)
  });
}

function strokeToJson(stroke: StrokeStyle | undefined): StrokeStyleJson | undefined {
  if (!stroke) {
    return undefined;
  }

  return omitEmpty(withOptional({
    width: stroke.width === undefined ? undefined : roundJsonNumber(stroke.width),
    type: stroke.type,
    color: stroke.color ? [...stroke.color] : undefined
  }));
}

function fillToJson(fill: FillStyle | undefined): FillStyleJson | undefined {
  if (!fill) {
    return undefined;
  }

  return omitEmpty(withOptional({
    type: fill.type,
    color: fill.color ? [...fill.color] : undefined
  }));
}

function textEffectsToJson(effects: TextEffects | undefined): TextEffectsJson | undefined {
  if (!effects) {
    return undefined;
  }

  // effects 中的 unknownEntries 只服务 KiCad round-trip，JSON 快照不持有这些 CST 引用。
  return omitEmpty(withOptional({
    font: fontToJson(effects.font),
    justify: effects.justify ? [...effects.justify] : undefined,
    hidden: effects.hidden
  }));
}

function fontToJson(font: TextEffects['font']): TextEffectsJson['font'] | undefined {
  if (!font) {
    return undefined;
  }

  return omitEmpty(withOptional({
    size: pointToJson(font.size),
    bold: font.bold,
    italic: font.italic,
    face: font.face
  }));
}

function atToJson(at: KicadAt | undefined): KicadAtJson | undefined {
  if (!at) {
    return undefined;
  }

  return {
    x: roundJsonNumber(at.x),
    y: roundJsonNumber(at.y),
    rotation: roundJsonNumber(at.rotation)
  };
}

function pointToJson(point: KicadPoint | undefined): KicadPointJson | undefined {
  if (!point) {
    return undefined;
  }

  return requiredPointToJson(point);
}

function requiredPointToJson(point: KicadPoint): KicadPointJson {
  return {
    x: roundJsonNumber(point.x),
    y: roundJsonNumber(point.y)
  };
}

function roundJsonNumber(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

// exactOptionalPropertyTypes 下避免把空对象或 undefined 字段写入最终 JSON。
function omitEmpty<T extends Record<string, unknown>>(value: T): T | undefined {
  return Object.keys(value).length > 0 ? value : undefined;
}
