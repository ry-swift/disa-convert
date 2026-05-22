import {
  parseSExprDocument,
  SExprParseError,
  type SExprList,
  type SExprParseOptions
} from '@kicad-interop/sexpr';
import { isList, listHead } from '@kicad-interop/core';
import { parseKicadDocumentRoot } from '@kicad-interop/core';
import { parseKicadSymbolLibraryCst } from './parser.js';
import { GSCH_SYMBOL_LIBRARY_DIALECT, getSymbolLibraryDialect, type KicadSymbolLibraryDialect, type KicadSymbolLibraryFormatId } from './symbol-dialects.js';
import { cloneListWithoutSourceText, createSymbolAtom } from './gsch-sexpr-factory.js';
import type {
  KicadGraphicItemAst,
  KicadPinAst,
  KicadPropertyAst,
  KicadSymbolLibrary,
  KicadSymbolUnitAst,
  PinDisplayOptions,
  TextEffects
} from './types.js';
export { serializeGschSymbolLibraryFromIR, serializeKicadSymbolLibraryFromIR } from './gsch-symbol-library-serializer.js';

export interface UnsupportedGschUnknownEntry {
  readonly path: string;
  readonly head: string;
}
export interface ParsedSymbolLibraryByDialect {
  readonly formatId: KicadSymbolLibraryFormatId;
  readonly dialect: KicadSymbolLibraryDialect;
  readonly library: KicadSymbolLibrary;
}

export interface SymbolLibraryIRSerializeOptions {
  readonly trailingNewline?: boolean;
  readonly version?: number;
  readonly generator?: string;
  readonly generatorVersion?: string;
}

export interface GschSymbolLibrarySerializeOptions extends SymbolLibraryIRSerializeOptions {}

/**
 * 解析 `gsch_symbol_lib` 文本，并通过 root normalization 复用 KiCad symbol parser。
 */
export function parseGschSymbolLibrary(input: string, options: SExprParseOptions = {}): KicadSymbolLibrary {
  const document = parseSExprDocument(input, options);
  const expression = document.expressions[0];
  if (document.expressions.length !== 1 || !isList(expression)) {
    throw new SExprParseError('GSch symbol library must contain one root list');
  }

  return parseGschSymbolLibraryCst(expression);
}

/**
 * 根据符号库 root token 自动分派 KiCad native 或 GSch dialect parser。
 */
export function parseSymbolLibraryByDialect(
  input: string,
  options: SExprParseOptions = {}
): ParsedSymbolLibraryByDialect {
  const document = parseKicadDocumentRoot(input, options);
  if (document.kind !== 'symbol-library') {
    throw new SExprParseError('Root list must be a symbol library', document.root.span.start);
  }
  if (document.formatId === 'kicad-schematic') {
    throw new SExprParseError('Root list must be a symbol library', document.root.span.start);
  }

  const dialect = getSymbolLibraryDialect(document.formatId);
  if (!dialect) {
    throw new SExprParseError(`Unsupported symbol library dialect ${document.formatId}`, document.root.span.start);
  }

  const library = document.formatId === 'gsch-symbol-lib'
    ? parseGschSymbolLibraryCst(document.root)
    : parseKicadSymbolLibraryCst(document.root);
  return {
    formatId: dialect.formatId,
    dialect,
    library
  };
}

/**
 * 从已经解析好的 GSch root CST 构建 KiCad-compatible Symbol AST。
 */
export function parseGschSymbolLibraryCst(root: SExprList): KicadSymbolLibrary {
  if (listHead(root) !== GSCH_SYMBOL_LIBRARY_DIALECT.rootToken) {
    throw new SExprParseError('Root list must be gsch_symbol_lib', root.span.start);
  }

  const normalizedRoot = cloneListWithoutSourceText(root);
  normalizedRoot.items[0] = createSymbolAtom('kicad_symbol_lib', normalizedRoot.items[0]);
  return parseKicadSymbolLibraryCst(normalizedRoot);
}

/**
 * 找出当前 GSch IR exporter 不能安全表达的 AST unknown entry。
 *
 * `property/id` 是 GSch fixture 的已知扩展，导出时会按属性顺序重新写出；其他未知节点
 * 需要阻断 SDK 导出，避免调用方误以为私有语义已被保留。
 */
export function findUnsupportedGschSymbolLibraryUnknownEntries(
  library: KicadSymbolLibrary
): readonly UnsupportedGschUnknownEntry[] {
  const entries: UnsupportedGschUnknownEntry[] = [];
  collectUnknownEntries(entries, '$', library.unknownEntries);

  for (const symbol of library.symbols) {
    const symbolPath = `$.symbol[${symbol.name}]`;
    collectUnknownEntries(entries, symbolPath, symbol.unknownEntries);
    collectTextEffectsUnknownEntries(entries, `${symbolPath}.pinNames`, symbol.pinNames);
    collectTextEffectsUnknownEntries(entries, `${symbolPath}.pinNumbers`, symbol.pinNumbers);
    symbol.properties.forEach((property) => collectPropertyUnknownEntries(entries, `${symbolPath}.property[${property.key}]`, property));
    symbol.graphics.forEach((graphic, index) => collectGraphicUnknownEntries(entries, `${symbolPath}.graphic[${index}]`, graphic));
    symbol.pins.forEach((pin, index) => collectPinUnknownEntries(entries, `${symbolPath}.pin[${index}]`, pin));
    symbol.units.forEach((unit) => collectUnitUnknownEntries(entries, symbolPath, unit));
  }

  return entries;
}

function collectUnitUnknownEntries(
  entries: UnsupportedGschUnknownEntry[],
  symbolPath: string,
  unit: KicadSymbolUnitAst
): void {
  const unitPath = `${symbolPath}.unit[${unit.name}]`;
  collectUnknownEntries(entries, unitPath, unit.unknownEntries);
  unit.graphics.forEach((graphic, index) => collectGraphicUnknownEntries(entries, `${unitPath}.graphic[${index}]`, graphic));
  unit.pins.forEach((pin, index) => collectPinUnknownEntries(entries, `${unitPath}.pin[${index}]`, pin));
}

function collectPropertyUnknownEntries(
  entries: UnsupportedGschUnknownEntry[],
  path: string,
  property: KicadPropertyAst
): void {
  collectUnknownEntries(entries, path, property.unknownEntries.filter((entry) => entry.head !== 'id'));
  collectEffectsUnknownEntries(entries, `${path}.effects`, property.effects);
}

function collectGraphicUnknownEntries(
  entries: UnsupportedGschUnknownEntry[],
  path: string,
  graphic: KicadGraphicItemAst
): void {
  collectUnknownEntries(entries, path, graphic.unknownEntries);
  collectUnknownEntries(entries, `${path}.stroke`, graphic.stroke?.unknownEntries ?? []);
  collectUnknownEntries(entries, `${path}.fill`, graphic.fill?.unknownEntries ?? []);
  collectEffectsUnknownEntries(entries, `${path}.effects`, graphic.effects);
}

function collectPinUnknownEntries(entries: UnsupportedGschUnknownEntry[], path: string, pin: KicadPinAst): void {
  collectUnknownEntries(entries, path, pin.unknownEntries);
  collectEffectsUnknownEntries(entries, `${path}.name.effects`, pin.nameEffects);
  collectEffectsUnknownEntries(entries, `${path}.number.effects`, pin.numberEffects);
}

function collectTextEffectsUnknownEntries(
  entries: UnsupportedGschUnknownEntry[],
  path: string,
  options: PinDisplayOptions | undefined
): void {
  collectUnknownEntries(entries, path, options?.unknownEntries ?? []);
}

function collectEffectsUnknownEntries(
  entries: UnsupportedGschUnknownEntry[],
  path: string,
  effects: TextEffects | undefined
): void {
  collectUnknownEntries(entries, path, effects?.unknownEntries ?? []);
}

function collectUnknownEntries(
  entries: UnsupportedGschUnknownEntry[],
  path: string,
  unknownEntries: readonly { readonly head: string }[]
): void {
  entries.push(...unknownEntries.map((entry) => ({ path, head: entry.head })));
}
