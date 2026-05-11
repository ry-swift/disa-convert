import { toSymbolLibraryJson } from '@kicad-interop/symbol';
import type {
  FillStyle,
  KicadAt,
  KicadPoint,
  PropertyIR,
  StrokeStyle,
  TextEffects
} from '@kicad-interop/symbol';
import type { SchematicIR } from './schematic-types.js';

export interface SchematicJsonSerializeOptions {
  readonly space?: number;
  readonly trailingNewline?: boolean;
}

/**
 * 将 Schematic IR 转为安全 JSON 对象投影。
 *
 * Schematic JSON 是跨端 SDK 暴露的业务快照，不是 KiCad 官方格式。这里按白名单重建
 * 对象，避免把 CST source/span/unknownEntries 等解析内部引用泄漏给 Web、Worker 或 PC 宿主。
 */
export function toSchematicJson(ir: SchematicIR): Record<string, unknown> {
  return compactObject({
    version: ir.version,
    generator: ir.generator,
    generatorVersion: ir.generatorVersion,
    uuid: ir.uuid,
    paper: ir.paper,
    embeddedFonts: ir.embeddedFonts,
    libSymbols: toSymbolLibraryJson({ symbols: ir.libSymbols }).symbols,
    symbols: ir.symbols.map((symbol) => compactObject({
      id: symbol.id,
      libId: symbol.libId,
      at: atToJson(symbol.at),
      unit: symbol.unit,
      bodyStyle: symbol.bodyStyle,
      uuid: symbol.uuid,
      properties: symbol.properties.map(propertyToJson),
      pins: symbol.pins.map((pin) => compactObject({
        number: pin.number,
        uuid: pin.uuid
      })),
      instances: symbol.instances ? {
        projects: symbol.instances.projects.map((project) => ({
          name: project.name,
          paths: project.paths.map((path) => compactObject({
            path: path.path,
            reference: path.reference,
            unit: path.unit
          }))
        }))
      } : undefined
    })),
    wires: ir.wires.map((wire) => polylineToJson(wire)),
    buses: ir.buses.map((bus) => polylineToJson(bus)),
    busEntries: ir.busEntries.map((entry) => compactObject({
      id: entry.id,
      at: atToJson(entry.at),
      size: pointToJson(entry.size),
      stroke: strokeToJson(entry.stroke),
      uuid: entry.uuid
    })),
    junctions: ir.junctions.map((junction) => compactObject({
      id: junction.id,
      at: atToJson(junction.at),
      diameter: junction.diameter === undefined ? undefined : roundJsonNumber(junction.diameter),
      color: junction.color ? [...junction.color] : undefined,
      uuid: junction.uuid
    })),
    noConnects: ir.noConnects.map((item) => compactObject({
      id: item.id,
      at: atToJson(item.at),
      uuid: item.uuid
    })),
    labels: ir.labels.map(labelToJson),
    globalLabels: ir.globalLabels.map((label) => compactObject({
      ...labelToJson(label),
      shape: label.shape
    })),
    hierarchicalLabels: ir.hierarchicalLabels.map((label) => compactObject({
      ...labelToJson(label),
      shape: label.shape
    })),
    sheets: ir.sheets.map((sheet) => compactObject({
      id: sheet.id,
      at: atToJson(sheet.at),
      size: pointToJson(sheet.size),
      fieldsAutoplaced: sheet.fieldsAutoplaced,
      stroke: strokeToJson(sheet.stroke),
      fill: fillToJson(sheet.fill),
      properties: sheet.properties.map(propertyToJson),
      pins: sheet.pins.map((pin) => compactObject({
        id: pin.id,
        name: pin.name,
        electricalType: pin.electricalType,
        at: atToJson(pin.at),
        effects: textEffectsToJson(pin.effects),
        uuid: pin.uuid
      })),
      instances: sheet.instances ? sheetInstancesToJson(sheet.instances) : undefined,
      uuid: sheet.uuid
    })),
    sheetInstances: sheetInstancesToJson(ir.sheetInstances)
  });
}

/**
 * 序列化 Schematic IR JSON，默认使用两空格缩进并保留尾随换行。
 */
export function serializeSchematicJson(
  ir: SchematicIR,
  options: SchematicJsonSerializeOptions = {}
): string {
  const content = JSON.stringify(toSchematicJson(ir), null, options.space ?? 2);
  return options.trailingNewline === false ? content : `${content}\n`;
}

/**
 * 转换 wire/bus 共享的 polyline JSON 结构。
 */
function polylineToJson(item: {
  readonly id: string;
  readonly points: readonly KicadPoint[];
  readonly stroke?: StrokeStyle;
  readonly uuid?: string;
}): Record<string, unknown> {
  return compactObject({
    id: item.id,
    points: item.points.map(requiredPointToJson),
    stroke: strokeToJson(item.stroke),
    uuid: item.uuid
  });
}

/**
 * 转换普通、全局和层级 label 的共享 JSON 字段。
 */
function labelToJson(label: {
  readonly id: string;
  readonly text: string;
  readonly at?: KicadAt;
  readonly fieldsAutoplaced?: boolean;
  readonly effects?: TextEffects;
  readonly properties: readonly PropertyIR[];
  readonly uuid?: string;
}): Record<string, unknown> {
  return compactObject({
    id: label.id,
    text: label.text,
    at: atToJson(label.at),
    fieldsAutoplaced: label.fieldsAutoplaced,
    effects: textEffectsToJson(label.effects),
    properties: label.properties.map(propertyToJson),
    uuid: label.uuid
  });
}

/**
 * 转换 sheet instances 的 paths/projects 两级结构。
 */
function sheetInstancesToJson(instances: SchematicIR['sheetInstances']): Record<string, unknown> {
  return {
    paths: instances.paths.map((path) => compactObject({
      id: path.id,
      path: path.path,
      page: path.page
    })),
    projects: instances.projects.map((project) => ({
      name: project.name,
      paths: project.paths.map((path) => compactObject({
        id: path.id,
        path: path.path,
        page: path.page
      }))
    }))
  };
}

/**
 * 转换 property 的可编辑字段和文本效果。
 */
function propertyToJson(property: PropertyIR): Record<string, unknown> {
  return compactObject({
    id: property.id,
    key: property.key,
    value: property.value,
    at: atToJson(property.at),
    hidden: property.hidden,
    effects: textEffectsToJson(property.effects)
  });
}

/**
 * 转换线型样式并省略空对象。
 */
function strokeToJson(stroke: StrokeStyle | undefined): Record<string, unknown> | undefined {
  if (!stroke) {
    return undefined;
  }
  return compactOptionalObject({
    width: stroke.width === undefined ? undefined : roundJsonNumber(stroke.width),
    type: stroke.type,
    color: stroke.color ? [...stroke.color] : undefined
  });
}

/**
 * 转换填充样式并省略空对象。
 */
function fillToJson(fill: FillStyle | undefined): Record<string, unknown> | undefined {
  if (!fill) {
    return undefined;
  }
  return compactOptionalObject({
    type: fill.type,
    color: fill.color ? [...fill.color] : undefined
  });
}

/**
 * 转换文本效果，保留字体、对齐和隐藏信息。
 */
function textEffectsToJson(effects: TextEffects | undefined): Record<string, unknown> | undefined {
  if (!effects) {
    return undefined;
  }
  return compactOptionalObject({
    font: effects.font ? compactOptionalObject({
      size: pointToJson(effects.font.size),
      bold: effects.font.bold,
      italic: effects.font.italic,
      face: effects.font.face
    }) : undefined,
    justify: effects.justify ? [...effects.justify] : undefined,
    hidden: effects.hidden
  });
}

/**
 * 转换带旋转角的 KiCad 放置点。
 */
function atToJson(at: KicadAt | undefined): Record<string, unknown> | undefined {
  if (!at) {
    return undefined;
  }
  return {
    x: roundJsonNumber(at.x),
    y: roundJsonNumber(at.y),
    rotation: roundJsonNumber(at.rotation)
  };
}

/**
 * 转换可选二维点。
 */
function pointToJson(point: KicadPoint | undefined): Record<string, unknown> | undefined {
  return point ? requiredPointToJson(point) : undefined;
}

/**
 * 转换必需二维点并统一四位小数精度。
 */
function requiredPointToJson(point: KicadPoint): Record<string, unknown> {
  return {
    x: roundJsonNumber(point.x),
    y: roundJsonNumber(point.y)
  };
}

/**
 * 将 JSON 数值规整到四位小数并消除负零。
 */
function roundJsonNumber(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

/**
 * 移除值为 undefined 的字段，保持 JSON 快照紧凑。
 */
function compactObject(input: Record<string, unknown>): Record<string, unknown> {
  return Object.fromEntries(Object.entries(input).filter(([, value]) => value !== undefined));
}

/**
 * 压缩对象并在无字段时返回 undefined。
 */
function compactOptionalObject(input: Record<string, unknown>): Record<string, unknown> | undefined {
  const compacted = compactObject(input);
  return Object.keys(compacted).length > 0 ? compacted : undefined;
}
