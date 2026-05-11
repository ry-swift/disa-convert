import { withOptional } from '@kicad-interop/core';
import { toSymbolLibraryIR } from '@kicad-interop/symbol';
import type {
  KicadSchematic,
  SchematicBusAst,
  SchematicBusEntryAst,
  SchematicBusEntryIR,
  SchematicBusIR,
  SchematicGlobalLabelAst,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelAst,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicInstancesAst,
  SchematicInstancesIR,
  SchematicJunctionAst,
  SchematicJunctionIR,
  SchematicLabelAst,
  SchematicLabelIR,
  SchematicNoConnectAst,
  SchematicNoConnectIR,
  SchematicPathInstanceAst,
  SchematicPathInstanceIR,
  SchematicProjectInstanceAst,
  SchematicProjectInstanceIR,
  SchematicSheetAst,
  SchematicSheetIR,
  SchematicSheetInstancesAst,
  SchematicSheetInstancesIR,
  SchematicSheetPathInstanceAst,
  SchematicSheetPathInstanceIR,
  SchematicSheetPinAst,
  SchematicSheetPinIR,
  SchematicSheetProjectInstanceAst,
  SchematicSheetProjectInstanceIR,
  SchematicSymbolInstanceAst,
  SchematicSymbolInstanceIR,
  SchematicWireAst,
  SchematicWireIR
} from './schematic-types.js';
import type { KicadPropertyAst, PropertyIR } from '@kicad-interop/symbol';

/**
 * 将 schematic AST 投影为 Web 渲染使用的 IR。
 *
 * @param schematic 已解析的 KiCad schematic AST。
 * @returns 以稳定 ID、mm 坐标和渲染友好集合组织的 schematic IR。
 */
export function toSchematicIR(schematic: KicadSchematic): SchematicIR {
  return withOptional({
    version: schematic.version,
    generator: schematic.generator,
    generatorVersion: schematic.generatorVersion,
    uuid: schematic.uuid,
    paper: schematic.paper,
    embeddedFonts: schematic.embeddedFonts,
    libSymbols: toSymbolLibraryIR({
      symbols: schematic.libSymbols.symbols,
      unknownEntries: schematic.libSymbols.unknownEntries,
      source: schematic.libSymbols.source ?? schematic.source
    }).symbols,
    symbols: schematic.symbols.map(schematicSymbolToIR),
    wires: schematic.wires.map(schematicWireToIR),
    buses: schematic.buses.map(schematicBusToIR),
    busEntries: schematic.busEntries.map(schematicBusEntryToIR),
    junctions: schematic.junctions.map(schematicJunctionToIR),
    noConnects: schematic.noConnects.map(schematicNoConnectToIR),
    labels: schematic.labels.map(schematicLabelToIR),
    globalLabels: schematic.globalLabels.map(schematicGlobalLabelToIR),
    hierarchicalLabels: schematic.hierarchicalLabels.map(schematicHierarchicalLabelToIR),
    sheets: schematic.sheets.map(schematicSheetToIR),
    sheetInstances: schematicSheetInstancesToIR(schematic.sheetInstances, 'sheet-instance')
  });
}

/**
 * 转换单个 schematic symbol instance，并把属性和 pin 引用挂到稳定实例 ID 下。
 */
function schematicSymbolToIR(symbol: SchematicSymbolInstanceAst, index: number): SchematicSymbolInstanceIR {
  const id = symbol.uuid ? `schematic-symbol:${symbol.uuid}` : `schematic-symbol:${index}`;

  return withOptional({
    id,
    libId: symbol.libId,
    at: symbol.at,
    unit: symbol.unit,
    bodyStyle: symbol.bodyStyle,
    uuid: symbol.uuid,
    properties: symbol.properties.map((property) => schematicPropertyToIR(property, id)),
    pins: symbol.pins.map((pin) => withOptional({
      number: pin.number,
      uuid: pin.uuid
    })),
    instances: symbol.instances ? schematicInstancesToIR(symbol.instances) : undefined
  });
}

/**
 * 把 schematic property 转成 renderer 可直接定位的属性 IR。
 */
function schematicPropertyToIR(property: KicadPropertyAst, symbolId: string): PropertyIR {
  return withOptional({
    id: `${symbolId}/property:${property.key}`,
    key: property.key,
    value: property.value,
    at: property.at,
    hidden: property.hidden,
    effects: property.effects
  });
}

/**
 * 转换 symbol instances 容器，仅保留渲染和导出需要的 project 路径信息。
 */
function schematicInstancesToIR(instances: SchematicInstancesAst): SchematicInstancesIR {
  return {
    projects: instances.projects.map(schematicProjectInstanceToIR)
  };
}

/**
 * 转换单个 project instance。
 */
function schematicProjectInstanceToIR(project: SchematicProjectInstanceAst): SchematicProjectInstanceIR {
  return {
    name: project.name,
    paths: project.paths.map(schematicPathInstanceToIR)
  };
}

/**
 * 转换 symbol path instance，保留 reference 与 unit 以支持层级实例标识。
 */
function schematicPathInstanceToIR(path: SchematicPathInstanceAst): SchematicPathInstanceIR {
  return withOptional({
    path: path.path,
    reference: path.reference,
    unit: path.unit
  });
}

/**
 * 转换 wire 节点并生成可选择的稳定 ID。
 */
function schematicWireToIR(wire: SchematicWireAst, index: number): SchematicWireIR {
  return withOptional({
    id: stableNodeId('wire', wire.uuid, index),
    points: wire.points,
    stroke: wire.stroke,
    uuid: wire.uuid
  });
}

/**
 * 转换 bus 节点，保持与 wire 相同的点列结构。
 */
function schematicBusToIR(bus: SchematicBusAst, index: number): SchematicBusIR {
  return withOptional({
    id: stableNodeId('bus', bus.uuid, index),
    points: bus.points,
    stroke: bus.stroke,
    uuid: bus.uuid
  });
}

/**
 * 转换 bus entry，并保留 KiCad 的 at/size 几何语义。
 */
function schematicBusEntryToIR(entry: SchematicBusEntryAst, index: number): SchematicBusEntryIR {
  return withOptional({
    id: stableNodeId('bus-entry', entry.uuid, index),
    at: entry.at,
    size: entry.size,
    stroke: entry.stroke,
    uuid: entry.uuid
  });
}

/**
 * 转换 junction；颜色和直径仍按 KiCad 原始单位交给渲染层处理。
 */
function schematicJunctionToIR(junction: SchematicJunctionAst, index: number): SchematicJunctionIR {
  return withOptional({
    id: stableNodeId('junction', junction.uuid, index),
    at: junction.at,
    diameter: junction.diameter,
    color: junction.color,
    uuid: junction.uuid
  });
}

/**
 * 转换 no-connect 标记。
 */
function schematicNoConnectToIR(noConnect: SchematicNoConnectAst, index: number): SchematicNoConnectIR {
  return withOptional({
    id: stableNodeId('no-connect', noConnect.uuid, index),
    at: noConnect.at,
    uuid: noConnect.uuid
  });
}

/**
 * 转换普通 label，并把其 property 关联到 label ID 下。
 */
function schematicLabelToIR(label: SchematicLabelAst, index: number): SchematicLabelIR {
  const id = stableNodeId('label', label.uuid, index);
  return withOptional({
    id,
    text: label.text,
    at: label.at,
    fieldsAutoplaced: label.fieldsAutoplaced,
    effects: label.effects,
    properties: label.properties.map((property) => schematicPropertyToIR(property, id)),
    uuid: label.uuid
  });
}

/**
 * 转换 global label，保留 shape 以支持不同 directive 外观。
 */
function schematicGlobalLabelToIR(label: SchematicGlobalLabelAst, index: number): SchematicGlobalLabelIR {
  const id = stableNodeId('global-label', label.uuid, index);
  return withOptional({
    id,
    text: label.text,
    at: label.at,
    fieldsAutoplaced: label.fieldsAutoplaced,
    effects: label.effects,
    properties: label.properties.map((property) => schematicPropertyToIR(property, id)),
    shape: label.shape,
    uuid: label.uuid
  });
}

/**
 * 转换 hierarchical label，保留 shape 以便 renderer 区分层级端口外观。
 */
function schematicHierarchicalLabelToIR(
  label: SchematicHierarchicalLabelAst,
  index: number
): SchematicHierarchicalLabelIR {
  const id = stableNodeId('hierarchical-label', label.uuid, index);
  return withOptional({
    id,
    text: label.text,
    at: label.at,
    fieldsAutoplaced: label.fieldsAutoplaced,
    effects: label.effects,
    properties: label.properties.map((property) => schematicPropertyToIR(property, id)),
    shape: label.shape,
    uuid: label.uuid
  });
}

/**
 * 转换 hierarchical sheet 及其 pins、properties 和实例路径。
 */
function schematicSheetToIR(sheet: SchematicSheetAst, index: number): SchematicSheetIR {
  const id = stableNodeId('sheet', sheet.uuid, index);
  return withOptional({
    id,
    at: sheet.at,
    size: sheet.size,
    fieldsAutoplaced: sheet.fieldsAutoplaced,
    stroke: sheet.stroke,
    fill: sheet.fill,
    properties: sheet.properties.map((property) => schematicPropertyToIR(property, id)),
    pins: sheet.pins.map((pin, pinIndex) => schematicSheetPinToIR(pin, id, pinIndex)),
    instances: sheet.instances ? schematicSheetInstancesToIR(sheet.instances, `${id}/instance`) : undefined,
    uuid: sheet.uuid
  });
}

/**
 * 转换 sheet pin，并用 sheet ID 参与生成局部稳定 ID。
 */
function schematicSheetPinToIR(pin: SchematicSheetPinAst, sheetId: string, index: number): SchematicSheetPinIR {
  return withOptional({
    id: stableNodeId(`${sheetId}/pin`, pin.uuid, index),
    name: pin.name,
    electricalType: pin.electricalType,
    at: pin.at,
    effects: pin.effects,
    uuid: pin.uuid
  });
}

/**
 * 转换 sheet instances 容器，调用方提供 ID 前缀区分顶层与 sheet 内部实例。
 */
function schematicSheetInstancesToIR(
  instances: SchematicSheetInstancesAst,
  idPrefix: string
): SchematicSheetInstancesIR {
  return {
    paths: instances.paths.map((path, index) => schematicSheetPathInstanceToIR(path, idPrefix, index)),
    projects: instances.projects.map((project) => schematicSheetProjectInstanceToIR(project, idPrefix))
  };
}

/**
 * 转换 sheet project instance，并把 project 名称纳入子路径 ID 前缀。
 */
function schematicSheetProjectInstanceToIR(
  project: SchematicSheetProjectInstanceAst,
  idPrefix: string
): SchematicSheetProjectInstanceIR {
  return {
    name: project.name,
    paths: project.paths.map((path, index) => schematicSheetPathInstanceToIR(path, `${idPrefix}/project:${project.name}`, index))
  };
}

/**
 * 转换 sheet path instance，路径为空时用索引兜底保证 ID 稳定。
 */
function schematicSheetPathInstanceToIR(
  path: SchematicSheetPathInstanceAst,
  idPrefix: string,
  index: number
): SchematicSheetPathInstanceIR {
  return withOptional({
    id: `${idPrefix}/path:${path.path || index}`,
    path: path.path,
    page: path.page
  });
}

/**
 * 优先使用 KiCad UUID 生成稳定节点 ID，缺失 UUID 时退回到列表索引。
 */
function stableNodeId(prefix: string, uuid: string | undefined, index: number): string {
  return uuid ? `${prefix}:${uuid}` : `${prefix}:${index}`;
}
