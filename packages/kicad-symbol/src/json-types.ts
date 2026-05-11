import type {
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint,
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

export interface BaseGraphicJson {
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

export type { KicadAt, KicadPoint };
