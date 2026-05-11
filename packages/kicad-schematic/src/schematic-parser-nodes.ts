import type { SExprList } from '@kicad-interop/sexpr';
import {
  atomValue,
  booleanListValue,
  collectUnknownEntries,
  directChildLists,
  firstChildList,
  numberValue,
  parseAt,
  parseColor,
  parseFill,
  parsePoint,
  parsePts,
  parseStroke,
  parseTextEffects,
  parseUuid,
  withOptional
} from '@kicad-interop/core';
import { parseKicadPropertyCst } from '@kicad-interop/symbol';
import type {
  SchematicBusAst,
  SchematicBusEntryAst,
  SchematicGlobalLabelAst,
  SchematicHierarchicalLabelAst,
  SchematicJunctionAst,
  SchematicLabelAst,
  SchematicNoConnectAst,
  SchematicSheetAst,
  SchematicSheetInstancesAst,
  SchematicSheetPathInstanceAst,
  SchematicSheetPinAst,
  SchematicSheetProjectInstanceAst,
  SchematicWireAst
} from './schematic-types.js';

const POLYLINE_NODE_KNOWN = new Set(['pts', 'stroke', 'uuid']);
const BUS_ENTRY_KNOWN = new Set(['at', 'size', 'stroke', 'uuid']);
const JUNCTION_KNOWN = new Set(['at', 'diameter', 'color', 'uuid']);
const NO_CONNECT_KNOWN = new Set(['at', 'uuid']);
const LABEL_KNOWN = new Set(['at', 'fields_autoplaced', 'effects', 'property', 'uuid']);
const DIRECTIVE_LABEL_KNOWN = new Set([...LABEL_KNOWN, 'shape']);
const SHEET_KNOWN = new Set(['at', 'size', 'fields_autoplaced', 'stroke', 'fill', 'uuid', 'property', 'pin', 'instances']);
const SHEET_PIN_KNOWN = new Set(['at', 'effects', 'uuid']);
const SHEET_INSTANCES_KNOWN = new Set(['path', 'project']);
const SHEET_PROJECT_INSTANCE_KNOWN = new Set(['path']);
const SHEET_PATH_INSTANCE_KNOWN = new Set(['page']);

/**
 * 解析普通导线节点，几何点仍保持 KiCad mm 坐标。
 */
export function parseSchematicWire(list: SExprList): SchematicWireAst {
  return parsePolylineNode(list, POLYLINE_NODE_KNOWN);
}

/**
 * 解析总线节点；结构与 wire 相同但语义由上层 IR 区分。
 */
export function parseSchematicBus(list: SExprList): SchematicBusAst {
  return parsePolylineNode(list, POLYLINE_NODE_KNOWN);
}

/**
 * 解析 wire/bus 共享的 polyline 结构。
 */
function parsePolylineNode(list: SExprList, known: ReadonlySet<string>): SchematicWireAst {
  const ptsList = firstChildList(list, 'pts');
  const strokeList = firstChildList(list, 'stroke');

  return withOptional({
    points: ptsList ? parsePts(ptsList) : [],
    stroke: strokeList ? parseStroke(strokeList) : undefined,
    uuid: parseUuid(list),
    unknownEntries: collectUnknownEntries(list, known),
    source: list
  });
}

/**
 * 解析 bus_entry 的起点、尺寸、线型和 UUID。
 */
export function parseSchematicBusEntry(list: SExprList): SchematicBusEntryAst {
  const atList = firstChildList(list, 'at');
  const sizeList = firstChildList(list, 'size');
  const strokeList = firstChildList(list, 'stroke');

  return withOptional({
    at: atList ? parseAt(atList) : undefined,
    size: sizeList ? parsePoint(sizeList) : undefined,
    stroke: strokeList ? parseStroke(strokeList) : undefined,
    uuid: parseUuid(list),
    unknownEntries: collectUnknownEntries(list, BUS_ENTRY_KNOWN),
    source: list
  });
}

/**
 * 解析 junction 的位置、直径和颜色；渲染半径由 renderer 再换算。
 */
export function parseSchematicJunction(list: SExprList): SchematicJunctionAst {
  const atList = firstChildList(list, 'at');
  const diameterList = firstChildList(list, 'diameter');

  return withOptional({
    at: atList ? parseAt(atList) : undefined,
    diameter: diameterList ? numberValue(diameterList.items[1]) : undefined,
    color: parseColor(list),
    uuid: parseUuid(list),
    unknownEntries: collectUnknownEntries(list, JUNCTION_KNOWN),
    source: list
  });
}

/**
 * 解析 no_connect 标记的位置和 UUID。
 */
export function parseSchematicNoConnect(list: SExprList): SchematicNoConnectAst {
  const atList = firstChildList(list, 'at');

  return withOptional({
    at: atList ? parseAt(atList) : undefined,
    uuid: parseUuid(list),
    unknownEntries: collectUnknownEntries(list, NO_CONNECT_KNOWN),
    source: list
  });
}

/**
 * 解析普通 net label。
 */
export function parseSchematicLabel(list: SExprList): SchematicLabelAst {
  return parseLabelBase(list, LABEL_KNOWN);
}

/**
 * 解析 global label，并额外读取 KiCad directive shape。
 */
export function parseSchematicGlobalLabel(list: SExprList): SchematicGlobalLabelAst {
  return withOptional({
    ...parseLabelBase(list, DIRECTIVE_LABEL_KNOWN),
    shape: atomValue(firstChildList(list, 'shape')?.items[1])
  });
}

/**
 * 解析 hierarchical label，并额外读取 KiCad directive shape。
 */
export function parseSchematicHierarchicalLabel(list: SExprList): SchematicHierarchicalLabelAst {
  return withOptional({
    ...parseLabelBase(list, DIRECTIVE_LABEL_KNOWN),
    shape: atomValue(firstChildList(list, 'shape')?.items[1])
  });
}

/**
 * 解析普通、全局、层级 label 共享的文本、位置、属性和文本效果。
 */
function parseLabelBase(list: SExprList, known: ReadonlySet<string>): SchematicLabelAst {
  const atList = firstChildList(list, 'at');
  const effectsList = firstChildList(list, 'effects');

  return withOptional({
    text: atomValue(list.items[1]) ?? '',
    at: atList ? parseAt(atList) : undefined,
    fieldsAutoplaced: booleanChildValue(list, 'fields_autoplaced'),
    effects: effectsList ? parseTextEffects(effectsList) : undefined,
    properties: directChildLists(list, 'property').map(parseKicadPropertyCst),
    uuid: parseUuid(list),
    unknownEntries: collectUnknownEntries(list, known),
    source: list
  });
}

/**
 * 解析 hierarchical sheet 的几何、样式、属性、sheet pin 和实例路径。
 */
export function parseSchematicSheet(list: SExprList): SchematicSheetAst {
  const atList = firstChildList(list, 'at');
  const sizeList = firstChildList(list, 'size');
  const strokeList = firstChildList(list, 'stroke');
  const fillList = firstChildList(list, 'fill');
  const instancesList = firstChildList(list, 'instances');

  return withOptional({
    at: atList ? parseAt(atList) : undefined,
    size: sizeList ? parsePoint(sizeList) : undefined,
    fieldsAutoplaced: booleanChildValue(list, 'fields_autoplaced'),
    stroke: strokeList ? parseStroke(strokeList) : undefined,
    fill: fillList ? parseFill(fillList) : undefined,
    uuid: parseUuid(list),
    properties: directChildLists(list, 'property').map(parseKicadPropertyCst),
    pins: directChildLists(list, 'pin').map(parseSchematicSheetPin),
    instances: instancesList ? parseSchematicSheetInstances(instancesList) : undefined,
    unknownEntries: collectUnknownEntries(list, SHEET_KNOWN),
    source: list
  });
}

/**
 * 解析 sheet pin 的名称、电气类型、位置和文本效果。
 */
function parseSchematicSheetPin(list: SExprList): SchematicSheetPinAst {
  const atList = firstChildList(list, 'at');
  const effectsList = firstChildList(list, 'effects');

  return withOptional({
    name: atomValue(list.items[1]) ?? '',
    electricalType: atomValue(list.items[2]) ?? '',
    at: atList ? parseAt(atList) : undefined,
    effects: effectsList ? parseTextEffects(effectsList) : undefined,
    uuid: parseUuid(list),
    unknownEntries: collectUnknownEntries(list, SHEET_PIN_KNOWN),
    source: list
  });
}

/**
 * 解析 sheet_instances 根节点，兼容 KiCad 的 path 与 project 两种组织形式。
 */
export function parseSchematicSheetInstances(list: SExprList): SchematicSheetInstancesAst {
  return withOptional({
    paths: directChildLists(list, 'path').map(parseSchematicSheetPathInstance),
    projects: directChildLists(list, 'project').map(parseSchematicSheetProjectInstance),
    unknownEntries: collectUnknownEntries(list, SHEET_INSTANCES_KNOWN),
    source: list
  });
}

/**
 * 解析 sheet project instance，并展开其 path 子列表。
 */
function parseSchematicSheetProjectInstance(list: SExprList): SchematicSheetProjectInstanceAst {
  return {
    name: atomValue(list.items[1]) ?? '',
    paths: directChildLists(list, 'path').map(parseSchematicSheetPathInstance),
    unknownEntries: collectUnknownEntries(list, SHEET_PROJECT_INSTANCE_KNOWN),
    source: list
  };
}

/**
 * 解析 sheet path instance 的路径与页码。
 */
function parseSchematicSheetPathInstance(list: SExprList): SchematicSheetPathInstanceAst {
  return withOptional({
    path: atomValue(list.items[1]) ?? '',
    page: atomValue(firstChildList(list, 'page')?.items[1]),
    unknownEntries: collectUnknownEntries(list, SHEET_PATH_INSTANCE_KNOWN),
    source: list
  });
}

/**
 * 读取 schematic 节点中 KiCad `yes`/`no` 布尔子字段。
 */
function booleanChildValue(list: SExprList, head: string): boolean | undefined {
  const child = firstChildList(list, head);
  return child ? booleanListValue(child) : undefined;
}
