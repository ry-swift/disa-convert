import { SExprParseError, type SExprList } from '../sexpr/index.js';
import {
  atomValue,
  booleanListValue,
  childLists,
  collectUnknownEntries,
  listHead,
  numberValue,
  withOptional
} from './cst-utils.js';
import { parseKicadDocumentRoot } from './document.js';
import type { KicadSchematic } from './schematic-types.js';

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
    }
  }

  return withOptional({
    version,
    generator,
    generatorVersion,
    uuid,
    paper,
    embeddedFonts,
    unknownEntries: collectUnknownEntries(root, SCHEMATIC_ROOT_KNOWN),
    source: root
  });
}
