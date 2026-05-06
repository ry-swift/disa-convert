import { SExprParseError, type SExprList } from '../sexpr/index.js';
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
} from './cst-utils.js';
import { parseKicadDocumentRoot } from './document.js';
import { parseKicadPropertyCst, parseKicadSymbolDefinitionCst } from './parser.js';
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
export function parseKicadSchematic(input: string): KicadSchematic {
  const document = parseKicadDocumentRoot(input);
  if (document.kind !== 'schematic') {
    throw new SExprParseError('Root list must be kicad_sch', document.root.span.start);
  }
  return parseKicadSchematicCst(document.root);
}

// Phase 09 第一片只解析根元数据；其余已知 schematic 子节点暂不降级为 unknown，交给后续计划补齐 typed AST。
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

function parseSchematicLibrarySymbols(list: SExprList): SchematicLibrarySymbolsAst {
  return withOptional({
    symbols: directChildLists(list, 'symbol').map(parseKicadSymbolDefinitionCst),
    unknownEntries: collectUnknownEntries(list, LIB_SYMBOLS_KNOWN),
    source: list
  });
}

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

function parseSchematicInstances(list: SExprList): SchematicInstancesAst {
  return {
    projects: directChildLists(list, 'project').map(parseSchematicProjectInstance),
    unknownEntries: collectUnknownEntries(list, INSTANCES_KNOWN),
    source: list
  };
}

function parseSchematicProjectInstance(list: SExprList): SchematicProjectInstanceAst {
  return {
    name: atomValue(list.items[1]) ?? '',
    paths: directChildLists(list, 'path').map(parseSchematicPathInstance),
    unknownEntries: collectUnknownEntries(list, PROJECT_INSTANCE_KNOWN),
    source: list
  };
}

function parseSchematicPathInstance(list: SExprList): SchematicPathInstanceAst {
  return withOptional({
    path: atomValue(list.items[1]) ?? '',
    reference: atomValue(firstChildList(list, 'reference')?.items[1]),
    unit: numberValue(firstChildList(list, 'unit')?.items[1]),
    unknownEntries: collectUnknownEntries(list, PATH_INSTANCE_KNOWN),
    source: list
  });
}

function booleanChildValue(list: SExprList, head: string): boolean | undefined {
  const child = firstChildList(list, head);
  return child ? booleanListValue(child) : undefined;
}

function parseSchematicWire(list: SExprList): SchematicWireAst {
  return parsePolylineNode(list, POLYLINE_NODE_KNOWN);
}

function parseSchematicBus(list: SExprList): SchematicBusAst {
  return parsePolylineNode(list, POLYLINE_NODE_KNOWN);
}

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

function parseSchematicNoConnect(list: SExprList): SchematicNoConnectAst {
  const atList = firstChildList(list, 'at');

  return withOptional({
    at: atList ? parseAt(atList) : undefined,
    uuid: parseUuid(list),
    unknownEntries: collectUnknownEntries(list, NO_CONNECT_KNOWN),
    source: list
  });
}

function parseSchematicLabel(list: SExprList): SchematicLabelAst {
  return parseLabelBase(list, LABEL_KNOWN);
}

function parseSchematicGlobalLabel(list: SExprList): SchematicGlobalLabelAst {
  return withOptional({
    ...parseLabelBase(list, DIRECTIVE_LABEL_KNOWN),
    shape: atomValue(firstChildList(list, 'shape')?.items[1])
  });
}

function parseSchematicHierarchicalLabel(list: SExprList): SchematicHierarchicalLabelAst {
  return withOptional({
    ...parseLabelBase(list, DIRECTIVE_LABEL_KNOWN),
    shape: atomValue(firstChildList(list, 'shape')?.items[1])
  });
}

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

function parseSchematicSheetInstances(list: SExprList): SchematicSheetInstancesAst {
  return withOptional({
    paths: directChildLists(list, 'path').map(parseSchematicSheetPathInstance),
    projects: directChildLists(list, 'project').map(parseSchematicSheetProjectInstance),
    unknownEntries: collectUnknownEntries(list, SHEET_INSTANCES_KNOWN),
    source: list
  });
}

function parseSchematicSheetProjectInstance(list: SExprList): SchematicSheetProjectInstanceAst {
  return {
    name: atomValue(list.items[1]) ?? '',
    paths: directChildLists(list, 'path').map(parseSchematicSheetPathInstance),
    unknownEntries: collectUnknownEntries(list, SHEET_PROJECT_INSTANCE_KNOWN),
    source: list
  };
}

function parseSchematicSheetPathInstance(list: SExprList): SchematicSheetPathInstanceAst {
  return withOptional({
    path: atomValue(list.items[1]) ?? '',
    page: atomValue(firstChildList(list, 'page')?.items[1]),
    unknownEntries: collectUnknownEntries(list, SHEET_PATH_INSTANCE_KNOWN),
    source: list
  });
}
