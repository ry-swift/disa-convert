import {
  parseSExprDocument,
  printSExprDocument,
  SExprParseError,
  type SExprAtom,
  type SExprList,
  type SExprNode,
  type SExprParseOptions,
  type SourceSpan
} from '@kicad-interop/sexpr';
import { isList, listHead } from '@kicad-interop/core';
import { parseKicadDocumentRoot } from '@kicad-interop/core';
import { parseKicadSymbolLibraryCst } from './parser.js';
import { GSCH_SYMBOL_LIBRARY_DIALECT, getSymbolLibraryDialect, type KicadSymbolLibraryDialect, type KicadSymbolLibraryFormatId } from './symbol-dialects.js';
import type {
  FillStyle,
  GraphicItemIR,
  KicadAt,
  KicadGraphicItemAst,
  KicadPinAst,
  KicadPoint,
  KicadPropertyAst,
  KicadSymbolLibrary,
  KicadSymbolUnitAst,
  PinDisplayOptions,
  PinIR,
  PropertyIR,
  StrokeStyle,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR,
  TextEffects
} from './types.js';

export interface UnsupportedGschUnknownEntry {
  readonly path: string;
  readonly head: string;
}

export interface ParsedSymbolLibraryByDialect {
  readonly formatId: KicadSymbolLibraryFormatId;
  readonly dialect: KicadSymbolLibraryDialect;
  readonly library: KicadSymbolLibrary;
}

export interface GschSymbolLibrarySerializeOptions {
  readonly trailingNewline?: boolean;
  readonly version?: number;
  readonly generator?: string;
}

const SYNTHETIC_SPAN: SourceSpan = {
  start: { offset: 0, line: 1, column: 1 },
  end: { offset: 0, line: 1, column: 1 }
};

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
 * 将当前 SymbolLibraryIR 导出为 GSch 兼容的 S-expression 文本。
 *
 * 输出只表达 Symbol IR 中受支持的 symbol/property/pin/graphic 语义；Web、CLI 或 PC
 * 调用方负责保存文件，本函数不触碰文件系统、DOM 或外部命令。
 */
export function serializeGschSymbolLibraryFromIR(
  library: SymbolLibraryIR,
  options: GschSymbolLibrarySerializeOptions = {}
): string {
  const root = createList([
    createSymbolAtom(GSCH_SYMBOL_LIBRARY_DIALECT.rootToken),
    createList([createSymbolAtom('version'), createNumberAtom(options.version ?? library.version ?? 20211014)]),
    createList([createSymbolAtom('generator'), createSymbolAtom(options.generator ?? GSCH_SYMBOL_LIBRARY_DIALECT.defaultGenerator)]),
    ...library.symbols.map(symbolToList)
  ]);

  return printSExprDocument(
    { expressions: [root] },
    {
      trailingNewline: options.trailingNewline ?? true,
      style: GSCH_SYMBOL_LIBRARY_DIALECT.serializerStyle
    }
  );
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

function symbolToList(symbol: SymbolIR): SExprList {
  return createList([
    createSymbolAtom('symbol'),
    createStringAtom(symbol.name),
    ...optionalList(extendsToList(symbol.extends)),
    ...optionalList(pinDisplayOptionsToList('pin_names', symbol.pinNames)),
    ...optionalList(pinDisplayOptionsToList('pin_numbers', symbol.pinNumbers)),
    createList([createSymbolAtom('in_bom'), createBooleanAtom(true)]),
    createList([createSymbolAtom('on_board'), createBooleanAtom(true)]),
    ...symbol.properties.map(propertyToList),
    ...symbol.units.map(unitToList)
  ]);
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

function extendsToList(extendsName: string | undefined): SExprList | undefined {
  return extendsName === undefined
    ? undefined
    : createList([createSymbolAtom('extends'), createStringAtom(extendsName)]);
}

function pinDisplayOptionsToList(head: 'pin_names' | 'pin_numbers', options: PinDisplayOptions | undefined): SExprList | undefined {
  if (!options || (options.hidden === undefined && options.offset === undefined)) {
    return undefined;
  }

  return createList([
    createSymbolAtom(head),
    ...optionalList(options.hidden === undefined
      ? undefined
      : createList([createSymbolAtom('hide'), createBooleanAtom(options.hidden)])),
    ...optionalList(options.offset === undefined
      ? undefined
      : createList([createSymbolAtom('offset'), createNumberAtom(options.offset)]))
  ]);
}

function propertyToList(property: PropertyIR, index: number): SExprList {
  return createList([
    createSymbolAtom('property'),
    createStringAtom(property.key),
    createStringAtom(property.value),
    createList([createSymbolAtom('id'), createNumberAtom(index)]),
    ...optionalList(atToList(property.at)),
    ...optionalList(property.hidden === undefined
      ? undefined
      : createList([createSymbolAtom('hide'), createBooleanAtom(property.hidden)])),
    ...optionalList(textEffectsToList(property.effects))
  ]);
}

function unitToList(unit: SymbolUnitIR): SExprList {
  return createList([
    createSymbolAtom('symbol'),
    createStringAtom(unit.name),
    ...unit.graphics.map(graphicToList),
    ...unit.pins.map(pinToList)
  ]);
}

function graphicToList(graphic: GraphicItemIR): SExprList {
  const ast = graphic.ast;
  const common = [
    ...optionalList(strokeToList(ast.stroke)),
    ...optionalList(fillToList(ast.fill)),
    ...optionalList(textEffectsToList(ast.effects))
  ];

  switch (ast.kind) {
    case 'rectangle':
      return createList([
        createSymbolAtom('rectangle'),
        ...optionalList(pointToList('start', ast.start)),
        ...optionalList(pointToList('end', ast.end)),
        ...common
      ]);
    case 'polyline':
    case 'bezier':
      return createList([
        createSymbolAtom(ast.kind),
        createList([createSymbolAtom('pts'), ...ast.points.map((point) => pointToListRequired('xy', point))]),
        ...common
      ]);
    case 'circle':
      return createList([
        createSymbolAtom('circle'),
        ...optionalList(pointToList('center', ast.center)),
        ...optionalList(ast.radius === undefined ? undefined : createList([createSymbolAtom('radius'), createNumberAtom(ast.radius)])),
        ...common
      ]);
    case 'arc':
      return createList([
        createSymbolAtom('arc'),
        ...optionalList(pointToList('start', ast.start)),
        ...optionalList(pointToList('mid', ast.mid)),
        ...optionalList(pointToList('end', ast.end)),
        ...common
      ]);
    case 'text':
      return createList([
        createSymbolAtom('text'),
        createStringAtom(ast.value),
        ...optionalList(atToList(ast.at)),
        ...common
      ]);
  }
}

function pinToList(pin: PinIR): SExprList {
  return createList([
    createSymbolAtom('pin'),
    createSymbolAtom(pin.electricalType),
    createSymbolAtom(pin.graphicStyle),
    ...optionalList(atToList(pin.at)),
    ...optionalList(pin.length === undefined ? undefined : createList([createSymbolAtom('length'), createNumberAtom(pin.length)])),
    ...(pin.hidden ? [createSymbolAtom('hide')] : []),
    ...optionalList(pinTextToList('name', pin.name, pin.nameEffects)),
    ...optionalList(pinTextToList('number', pin.number, pin.numberEffects))
  ]);
}

function pinTextToList(head: 'name' | 'number', value: string | undefined, effects: TextEffects | undefined): SExprList | undefined {
  if (value === undefined) {
    return undefined;
  }
  return createList([
    createSymbolAtom(head),
    createStringAtom(value),
    ...optionalList(textEffectsToList(effects))
  ]);
}

function strokeToList(stroke: StrokeStyle | undefined): SExprList | undefined {
  if (!stroke) {
    return undefined;
  }

  return createList([
    createSymbolAtom('stroke'),
    ...optionalList(stroke.width === undefined ? undefined : createList([createSymbolAtom('width'), createNumberAtom(stroke.width)])),
    ...optionalList(stroke.type === undefined ? undefined : createList([createSymbolAtom('type'), createSymbolAtom(stroke.type)])),
    ...optionalList(colorToList(stroke.color))
  ]);
}

function fillToList(fill: FillStyle | undefined): SExprList | undefined {
  if (!fill) {
    return undefined;
  }

  return createList([
    createSymbolAtom('fill'),
    ...optionalList(fill.type === undefined ? undefined : createList([createSymbolAtom('type'), createSymbolAtom(fill.type)])),
    ...optionalList(colorToList(fill.color))
  ]);
}

function textEffectsToList(effects: TextEffects | undefined): SExprList | undefined {
  if (!effects) {
    return undefined;
  }

  const font = fontToList(effects);
  if (!font && effects.justify === undefined && effects.hidden === undefined) {
    return undefined;
  }

  return createList([
    createSymbolAtom('effects'),
    ...optionalList(font),
    ...optionalList(effects.justify === undefined
      ? undefined
      : createList([createSymbolAtom('justify'), ...effects.justify.map((value) => createSymbolAtom(value))])),
    ...(effects.hidden ? [createSymbolAtom('hide')] : [])
  ]);
}

function fontToList(effects: TextEffects): SExprList | undefined {
  const font = effects.font;
  if (!font) {
    return undefined;
  }

  return createList([
    createSymbolAtom('font'),
    ...optionalList(font.size === undefined ? undefined : pointToList('size', font.size)),
    ...optionalList(font.bold === undefined ? undefined : createList([createSymbolAtom('bold'), createBooleanAtom(font.bold)])),
    ...optionalList(font.italic === undefined ? undefined : createList([createSymbolAtom('italic'), createBooleanAtom(font.italic)])),
    ...optionalList(font.face === undefined ? undefined : createList([createSymbolAtom('face'), createStringAtom(font.face)]))
  ]);
}

function atToList(at: KicadAt | undefined): SExprList | undefined {
  if (!at) {
    return undefined;
  }
  return createList([
    createSymbolAtom('at'),
    createNumberAtom(at.x),
    createNumberAtom(at.y),
    createNumberAtom(at.rotation)
  ]);
}

function pointToList(head: string, point: KicadPoint | undefined): SExprList | undefined {
  if (!point) {
    return undefined;
  }
  return createList([
    createSymbolAtom(head),
    createNumberAtom(point.x),
    createNumberAtom(point.y)
  ]);
}

function pointToListRequired(head: string, point: KicadPoint): SExprList {
  return createList([
    createSymbolAtom(head),
    createNumberAtom(point.x),
    createNumberAtom(point.y)
  ]);
}

function colorToList(color: readonly number[] | undefined): SExprList | undefined {
  if (!color) {
    return undefined;
  }
  return createList([createSymbolAtom('color'), ...color.map(createNumberAtom)]);
}

function optionalList<T>(value: T | undefined): T[] {
  return value === undefined ? [] : [value];
}

function cloneListWithoutSourceText(list: SExprList): SExprList {
  return {
    kind: 'list',
    items: list.items.map(cloneNodeWithoutSourceText),
    span: list.span
  };
}

function cloneNodeWithoutSourceText(node: SExprNode): SExprNode {
  if (node.kind === 'atom') {
    return { ...node };
  }
  return cloneListWithoutSourceText(node);
}

function createList(items: SExprNode[], span: SourceSpan = SYNTHETIC_SPAN): SExprList {
  return { kind: 'list', items, span };
}

function createSymbolAtom(value: string, previous?: SExprNode): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'symbol',
    value,
    raw: value,
    span: previous?.span ?? SYNTHETIC_SPAN
  };
}

function createStringAtom(value: string): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'string',
    value,
    raw: value,
    span: SYNTHETIC_SPAN
  };
}

function createNumberAtom(value: number): SExprAtom {
  const raw = formatCoordinate(value);
  return {
    kind: 'atom',
    atomType: 'number',
    value: raw,
    raw,
    span: SYNTHETIC_SPAN
  };
}

function createBooleanAtom(value: boolean): SExprAtom {
  return createSymbolAtom(value ? 'yes' : 'no');
}

function formatCoordinate(value: number): string {
  if (!Number.isFinite(value)) {
    return '0';
  }
  const rounded = Math.round(value * 10000) / 10000;
  return Object.is(rounded, -0) ? '0' : String(rounded);
}
