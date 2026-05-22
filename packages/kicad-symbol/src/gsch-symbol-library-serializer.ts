import { printSExprDocument, type SExprList } from '@kicad-interop/sexpr';
import { GSCH_SYMBOL_LIBRARY_DIALECT, KICAD_SYMBOL_LIBRARY_DIALECT, type KicadSymbolLibraryDialect } from './symbol-dialects.js';
import type {
  FillStyle,
  GraphicItemIR,
  KicadAt,
  KicadPoint,
  PinDisplayOptions,
  PinIR,
  PropertyIR,
  StrokeStyle,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR,
  TextEffects
} from './types.js';
import {
  createBooleanAtom,
  createList,
  createNumberAtom,
  createStringAtom,
  createSymbolAtom
} from './gsch-sexpr-factory.js';
import type { GschSymbolLibrarySerializeOptions, SymbolLibraryIRSerializeOptions } from './gsch-symbol-library.js';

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
  return serializeSymbolLibraryFromIR(library, GSCH_SYMBOL_LIBRARY_DIALECT, options);
}

export function serializeKicadSymbolLibraryFromIR(
  library: SymbolLibraryIR,
  options: SymbolLibraryIRSerializeOptions = {}
): string {
  return serializeSymbolLibraryFromIR(library, KICAD_SYMBOL_LIBRARY_DIALECT, options);
}

function serializeSymbolLibraryFromIR(
  library: SymbolLibraryIR,
  dialect: KicadSymbolLibraryDialect,
  options: SymbolLibraryIRSerializeOptions
): string {
  const root = createList([
    createSymbolAtom(dialect.rootToken),
    createList([createSymbolAtom('version'), createNumberAtom(options.version ?? library.version ?? 20211014)]),
    createList([createSymbolAtom('generator'), createSymbolAtom(options.generator ?? dialect.defaultGenerator)]),
    ...optionalList(generatorVersionToList(options.generatorVersion ?? library.generatorVersion)),
    ...library.symbols.map(symbolToList)
  ]);

  return printSExprDocument(
    { expressions: [root] },
    {
      trailingNewline: options.trailingNewline ?? true,
      style: dialect.serializerStyle
    }
  );
}

function generatorVersionToList(generatorVersion: string | undefined): SExprList | undefined {
  return generatorVersion === undefined
    ? undefined
    : createList([createSymbolAtom('generator_version'), createStringAtom(generatorVersion)]);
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
