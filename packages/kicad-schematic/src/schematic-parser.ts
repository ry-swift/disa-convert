import { SExprParseError, type SExprList, type SExprParseOptions } from '@kicad-interop/sexpr';
import {
  atomValue,
  booleanListValue,
  childLists,
  collectUnknownEntries,
  directChildLists,
  firstChildList,
  listHead,
  numberValue,
  parseColor,
  parseAt,
  parseFill,
  parsePoint,
  parsePts,
  parseStroke,
  parseTextEffects,
  parseUuid,
  withOptional
} from '@kicad-interop/core';
import { parseKicadDocumentRoot } from '@kicad-interop/core';
import { parseKicadPropertyCst, parseKicadSymbolDefinitionCst } from '@kicad-interop/symbol';
import type {
  KicadSchematic,
  SchematicInstancesAst,
  SchematicLibrarySymbolsAst,
  SchematicPathInstanceAst,
  SchematicProjectInstanceAst,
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
  SchematicSymbolInstanceAst,
  SchematicSymbolPinAst,
  SchematicWireAst
} from './schematic-types.js';

const SCHEMATIC_ROOT_KNOWN = new Set([
  'version',
  'generator',
  'generator_version',
  'uuid',
  'paper',
  'lib_symbols',
  'symbol',
  'wire',
  'bus',
  'bus_entry',
  'junction',
  'no_connect',
  'label',
  'global_label',
  'hierarchical_label',
  'sheet',
  'sheet_instances',
  'embedded_fonts'
]);
const LIB_SYMBOLS_KNOWN = new Set(['symbol']);
const SYMBOL_INSTANCE_KNOWN = new Set([
  'lib_id',
  'at',
  'unit',
  'body_style',
  'exclude_from_sim',
  'in_bom',
  'on_board',
  'in_pos_files',
  'dnp',
  'fields_autoplaced',
  'uuid',
  'property',
  'pin',
  'instances'
]);
const SYMBOL_PIN_KNOWN = new Set(['uuid']);
const INSTANCES_KNOWN = new Set(['project']);
const PROJECT_INSTANCE_KNOWN = new Set(['path']);
const PATH_INSTANCE_KNOWN = new Set(['reference', 'unit']);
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

// 文件级入口必须先经过共享 KiCad document root 识别，避免 schematic parser 接收错误根节点。
/**
 * 解析完整 KiCad schematic 文本为强类型 AST。
 *
 * @param input `.kicad_sch` 文件内容。
 * @param options S-expression 资源上限；默认使用共享安全上限。
 * @returns 保留 source 与 unknownEntries 的 schematic AST。
 * @throws SExprParseError 当根节点不是 `kicad_sch` 或关键字段缺失时抛出。
 */
export function parseKicadSchematic(input: string, options: SExprParseOptions = {}): KicadSchematic {
  const document = parseKicadDocumentRoot(input, options);
  if (document.kind !== 'schematic') {
    throw new SExprParseError('Root list must be kicad_sch', document.root.span.start);
  }
  return parseKicadSchematicCst(document.root);
}

// Phase 09 第一片只解析根元数据；其余已知 schematic 子节点暂不降级为 unknown，交给后续计划补齐 typed AST。
/**
 * 从 schematic 根 CST 构建 typed AST，并保留未知字段用于后续无损回写。
 */
export function parseKicadSchematicCst(root: SExprList): KicadSchematic {
  if (listHead(root) !== 'kicad_sch') {
    throw new SExprParseError('Root list must be kicad_sch', root.span.start);
  }

  let version: number | undefined;
  let generator: string | undefined;
  let generatorVersion: string | undefined;
  let uuid: string | undefined;
  let paper: string | undefined;
  let embeddedFonts: boolean | undefined;
  let libSymbols: SchematicLibrarySymbolsAst = {
    symbols: [],
    unknownEntries: []
  };
  const symbols: SchematicSymbolInstanceAst[] = [];
  const wires: SchematicWireAst[] = [];
  const buses: SchematicBusAst[] = [];
  const busEntries: SchematicBusEntryAst[] = [];
  const junctions: SchematicJunctionAst[] = [];
  const noConnects: SchematicNoConnectAst[] = [];
  const labels: SchematicLabelAst[] = [];
  const globalLabels: SchematicGlobalLabelAst[] = [];
  const hierarchicalLabels: SchematicHierarchicalLabelAst[] = [];
  const sheets: SchematicSheetAst[] = [];
  let sheetInstances: SchematicSheetInstancesAst = {
    paths: [],
    projects: [],
    unknownEntries: []
  };

  for (const child of childLists(root)) {
    switch (listHead(child)) {
      case 'version':
        version = numberValue(child.items[1]);
        break;
      case 'generator':
        generator = atomValue(child.items[1]);
        break;
      case 'generator_version':
        generatorVersion = atomValue(child.items[1]);
        break;
      case 'uuid':
        uuid = atomValue(child.items[1]);
        break;
      case 'paper':
        paper = atomValue(child.items[1]);
        break;
      case 'embedded_fonts':
        embeddedFonts = booleanListValue(child);
        break;
      case 'lib_symbols':
        libSymbols = parseSchematicLibrarySymbols(child);
        break;
      case 'symbol':
        symbols.push(parseSchematicSymbolInstance(child));
        break;
      case 'wire':
        wires.push(parseSchematicWire(child));
        break;
      case 'bus':
        buses.push(parseSchematicBus(child));
        break;
      case 'bus_entry':
        busEntries.push(parseSchematicBusEntry(child));
        break;
      case 'junction':
        junctions.push(parseSchematicJunction(child));
        break;
      case 'no_connect':
        noConnects.push(parseSchematicNoConnect(child));
        break;
      case 'label':
        labels.push(parseSchematicLabel(child));
        break;
      case 'global_label':
        globalLabels.push(parseSchematicGlobalLabel(child));
        break;
      case 'hierarchical_label':
        hierarchicalLabels.push(parseSchematicHierarchicalLabel(child));
        break;
      case 'sheet':
        sheets.push(parseSchematicSheet(child));
        break;
      case 'sheet_instances':
        sheetInstances = parseSchematicSheetInstances(child);
        break;
    }
  }

  return withOptional({
    version,
    generator,
    generatorVersion,
    uuid,
    paper,
    embeddedFonts,
    libSymbols,
    symbols,
    wires,
    buses,
    busEntries,
    junctions,
    noConnects,
    labels,
    globalLabels,
    hierarchicalLabels,
    sheets,
    sheetInstances,
    unknownEntries: collectUnknownEntries(root, SCHEMATIC_ROOT_KNOWN),
    source: root
  });
}

/**
 * 解析 schematic 内嵌 `lib_symbols`，复用符号库 parser 保持符号语义一致。
 */
function parseSchematicLibrarySymbols(list: SExprList): SchematicLibrarySymbolsAst {
  return withOptional({
    symbols: directChildLists(list, 'symbol').map(parseKicadSymbolDefinitionCst),
    unknownEntries: collectUnknownEntries(list, LIB_SYMBOLS_KNOWN),
    source: list
  });
}

/**
 * 解析 schematic 中的符号实例，连接 lib_id、放置姿态、属性、引脚和实例路径。
 */
function parseSchematicSymbolInstance(list: SExprList): SchematicSymbolInstanceAst {
  const libId = atomValue(firstChildList(list, 'lib_id')?.items[1]);
  if (!libId) {
    throw new SExprParseError('Schematic symbol instance is missing lib_id', list.span.start);
  }

  const atList = firstChildList(list, 'at');
  const properties = directChildLists(list, 'property').map(parseKicadPropertyCst);
  const pins = directChildLists(list, 'pin').map(parseSchematicSymbolPin);
  const instancesList = firstChildList(list, 'instances');

  return withOptional({
    libId,
    at: atList ? parseAt(atList) : undefined,
    unit: numberValue(firstChildList(list, 'unit')?.items[1]),
    bodyStyle: numberValue(firstChildList(list, 'body_style')?.items[1]),
    excludeFromSim: booleanChildValue(list, 'exclude_from_sim'),
    inBom: booleanChildValue(list, 'in_bom'),
    onBoard: booleanChildValue(list, 'on_board'),
    inPosFiles: booleanChildValue(list, 'in_pos_files'),
    dnp: booleanChildValue(list, 'dnp'),
    fieldsAutoplaced: booleanChildValue(list, 'fields_autoplaced'),
    uuid: atomValue(firstChildList(list, 'uuid')?.items[1]),
    properties,
    pins,
    instances: instancesList ? parseSchematicInstances(instancesList) : undefined,
    unknownEntries: collectUnknownEntries(list, SYMBOL_INSTANCE_KNOWN),
    source: list
  });
}

/**
 * 解析符号实例 pin 引用，number 是与库符号 pin 对齐的最小必需字段。
 */
function parseSchematicSymbolPin(list: SExprList): SchematicSymbolPinAst {
  const number = atomValue(list.items[1]);
  if (number === undefined) {
    throw new SExprParseError('Schematic symbol pin is missing number', list.span.start);
  }

  return withOptional({
    number,
    uuid: atomValue(firstChildList(list, 'uuid')?.items[1]),
    unknownEntries: collectUnknownEntries(list, SYMBOL_PIN_KNOWN),
    source: list
  });
}

/**
 * 解析 symbol 的 `instances` 子树，用于保留多项目路径引用关系。
 */
function parseSchematicInstances(list: SExprList): SchematicInstancesAst {
  return {
    projects: directChildLists(list, 'project').map(parseSchematicProjectInstance),
    unknownEntries: collectUnknownEntries(list, INSTANCES_KNOWN),
    source: list
  };
}

/**
 * 解析单个 project instance 及其 path 列表。
 */
function parseSchematicProjectInstance(list: SExprList): SchematicProjectInstanceAst {
  return {
    name: atomValue(list.items[1]) ?? '',
    paths: directChildLists(list, 'path').map(parseSchematicPathInstance),
    unknownEntries: collectUnknownEntries(list, PROJECT_INSTANCE_KNOWN),
    source: list
  };
}

/**
 * 解析 symbol instance path 的引用名和 unit 编号。
 */
function parseSchematicPathInstance(list: SExprList): SchematicPathInstanceAst {
  return withOptional({
    path: atomValue(list.items[1]) ?? '',
    reference: atomValue(firstChildList(list, 'reference')?.items[1]),
    unit: numberValue(firstChildList(list, 'unit')?.items[1]),
    unknownEntries: collectUnknownEntries(list, PATH_INSTANCE_KNOWN),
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

/**
 * 解析普通导线节点，几何点仍保持 KiCad mm 坐标。
 */
function parseSchematicWire(list: SExprList): SchematicWireAst {
  return parsePolylineNode(list, POLYLINE_NODE_KNOWN);
}

/**
 * 解析总线节点；结构与 wire 相同但语义由上层 IR 区分。
 */
function parseSchematicBus(list: SExprList): SchematicBusAst {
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
function parseSchematicBusEntry(list: SExprList): SchematicBusEntryAst {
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
function parseSchematicJunction(list: SExprList): SchematicJunctionAst {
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
function parseSchematicNoConnect(list: SExprList): SchematicNoConnectAst {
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
function parseSchematicLabel(list: SExprList): SchematicLabelAst {
  return parseLabelBase(list, LABEL_KNOWN);
}

/**
 * 解析 global label，并额外读取 KiCad directive shape。
 */
function parseSchematicGlobalLabel(list: SExprList): SchematicGlobalLabelAst {
  return withOptional({
    ...parseLabelBase(list, DIRECTIVE_LABEL_KNOWN),
    shape: atomValue(firstChildList(list, 'shape')?.items[1])
  });
}

/**
 * 解析 hierarchical label，并额外读取 KiCad directive shape。
 */
function parseSchematicHierarchicalLabel(list: SExprList): SchematicHierarchicalLabelAst {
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
function parseSchematicSheet(list: SExprList): SchematicSheetAst {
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
function parseSchematicSheetInstances(list: SExprList): SchematicSheetInstancesAst {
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
