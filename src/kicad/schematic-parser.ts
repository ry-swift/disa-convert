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
  parseAt,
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
  SchematicSymbolInstanceAst,
  SchematicSymbolPinAst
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
