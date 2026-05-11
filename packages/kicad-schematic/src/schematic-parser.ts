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
  parseAt,
  withOptional
} from '@kicad-interop/core';
import { parseKicadDocumentRoot } from '@kicad-interop/core';
import { parseKicadPropertyCst, parseKicadSymbolDefinitionCst } from '@kicad-interop/symbol';
import {
  parseSchematicBus,
  parseSchematicBusEntry,
  parseSchematicGlobalLabel,
  parseSchematicHierarchicalLabel,
  parseSchematicJunction,
  parseSchematicLabel,
  parseSchematicNoConnect,
  parseSchematicSheet,
  parseSchematicSheetInstances,
  parseSchematicWire
} from './schematic-parser-nodes.js';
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
