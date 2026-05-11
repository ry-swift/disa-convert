import { SExprParseError, type SExprList } from '@kicad-interop/sexpr';
import {
  atomValue,
  booleanListValue,
  childLists,
  collectUnknownEntries,
  firstChildList,
  listHead,
  numberValue,
  optionalBooleanChild,
  parseAt,
  parseFill,
  parsePinDisplayOptions,
  parsePoint,
  parsePts,
  parseStroke,
  parseTextEffects,
  optionalBooleanOrFlagChild,
  withOptional
} from '@kicad-interop/core';
import { parseKicadDocumentRoot } from '@kicad-interop/core';
import type {
  KicadGraphicItemAst,
  KicadPinAst,
  KicadPropertyAst,
  KicadSymbolAst,
  KicadSymbolLibrary,
  KicadSymbolUnitAst,
  TextEffects
} from './types.js';

const ROOT_KNOWN = new Set(['version', 'generator', 'generator_version', 'symbol']);
const SYMBOL_KNOWN = new Set([
  'pin_names',
  'pin_numbers',
  'exclude_from_sim',
  'in_bom',
  'on_board',
  'in_pos_files',
  'duplicate_pin_numbers_are_jumpers',
  'property',
  'symbol',
  'embedded_fonts',
  'extends',
  'rectangle',
  'polyline',
  'circle',
  'arc',
  'bezier',
  'text',
  'pin'
]);
const UNIT_KNOWN = new Set(['rectangle', 'polyline', 'circle', 'arc', 'bezier', 'text', 'pin']);
const PROPERTY_KNOWN = new Set(['at', 'show_name', 'do_not_autoplace', 'hide', 'effects']);
const GRAPHIC_KNOWN = new Set(['start', 'end', 'pts', 'center', 'radius', 'mid', 'stroke', 'fill', 'at', 'effects']);
const PIN_KNOWN = new Set(['at', 'length', 'hide', 'name', 'number']);

// 文件级转换入口：原始 `.kicad_sym` 文本先进入通用 S-expression parser，
// 得到只理解括号/atom/字符串的 CST；随后再交给 KiCad 语义层校验根节点和字段含义。
/**
 * 解析完整 KiCad 符号库文本为 Symbol AST。
 *
 * @param input `.kicad_sym` 文件内容。
 * @returns 保留 source 和 unknownEntries 的符号库 AST。
 * @throws SExprParseError 当根节点不是 `kicad_symbol_lib` 或关键字段缺失时抛出。
 */
export function parseKicadSymbolLibrary(input: string): KicadSymbolLibrary {
  const document = parseKicadDocumentRoot(input);
  if (document.kind !== 'symbol-library') {
    throw new SExprParseError('Root list must be kicad_symbol_lib', document.root.span.start);
  }
  return parseKicadSymbolLibraryCst(document.root);
}

// CST -> KiCad Symbol AST：
// 这里开始识别 KiCad 文件格式本身的业务语义，例如库版本、生成器和多个 symbol。
// `source` 和 `unknownEntries` 会被保留下来，保证暂未理解的新字段不会在回写时被静默丢弃。
/**
 * 从已经解析好的根 CST 构建 KiCad 符号库 AST。
 */
export function parseKicadSymbolLibraryCst(root: SExprList): KicadSymbolLibrary {
  if (listHead(root) !== 'kicad_symbol_lib') {
    throw new SExprParseError('Root list must be kicad_symbol_lib', root.span.start);
  }

  const symbols: KicadSymbolAst[] = [];
  let version: number | undefined;
  let generator: string | undefined;
  let generatorVersion: string | undefined;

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
      case 'symbol':
        symbols.push(parseSymbol(child));
        break;
    }
  }

  return withOptional({
    version,
    generator,
    generatorVersion,
    symbols,
    unknownEntries: collectUnknownEntries(root, ROOT_KNOWN),
    source: root
  });
}

/**
 * 解析单个 `symbol` 列表，供库解析和局部测试复用。
 */
export function parseKicadSymbolDefinitionCst(list: SExprList): KicadSymbolAst {
  return parseSymbol(list);
}

/**
 * 解析单个 KiCad `property` 列表。
 */
export function parseKicadPropertyCst(list: SExprList): KicadPropertyAst {
  return parseProperty(list);
}

// symbol 是 KiCad 符号库的核心业务实体：
// 顶层字段描述器件属性和显示策略，嵌套的 `symbol` 节点通常承载具体 unit 的图元和引脚。
/**
 * 解析符号定义，保留顶层图元、嵌套 unit 和显示策略。
 */
function parseSymbol(list: SExprList): KicadSymbolAst {
  const name = atomValue(list.items[1]);
  if (!name) {
    throw new SExprParseError('KiCad symbol is missing a name', list.span.start);
  }

  const properties: KicadPropertyAst[] = [];
  const graphics: KicadGraphicItemAst[] = [];
  const pins: KicadPinAst[] = [];
  const units: KicadSymbolUnitAst[] = [];
  let extendsName: string | undefined;
  let pinNames: KicadSymbolAst['pinNames'];
  let pinNumbers: KicadSymbolAst['pinNumbers'];
  let excludeFromSim: boolean | undefined;
  let inBom: boolean | undefined;
  let onBoard: boolean | undefined;
  let inPosFiles: boolean | undefined;
  let duplicatePinNumbersAreJumpers: boolean | undefined;
  let embeddedFonts: boolean | undefined;

  for (const child of childLists(list)) {
    switch (listHead(child)) {
      case 'pin_names':
        pinNames = parsePinDisplayOptions(child);
        break;
      case 'pin_numbers':
        pinNumbers = parsePinDisplayOptions(child);
        break;
      case 'exclude_from_sim':
        excludeFromSim = booleanListValue(child);
        break;
      case 'in_bom':
        inBom = booleanListValue(child);
        break;
      case 'on_board':
        onBoard = booleanListValue(child);
        break;
      case 'in_pos_files':
        inPosFiles = booleanListValue(child);
        break;
      case 'duplicate_pin_numbers_are_jumpers':
        duplicatePinNumbersAreJumpers = booleanListValue(child);
        break;
      case 'property':
        properties.push(parseProperty(child));
        break;
      case 'symbol':
        units.push(parseSymbolUnit(child));
        break;
      case 'embedded_fonts':
        embeddedFonts = booleanListValue(child);
        break;
      case 'extends':
        extendsName = atomValue(child.items[1]);
        break;
      case 'rectangle':
      case 'polyline':
      case 'circle':
      case 'arc':
      case 'bezier':
      case 'text':
        graphics.push(parseGraphic(child));
        break;
      case 'pin':
        pins.push(parsePin(child));
        break;
    }
  }

  return withOptional({
    name,
    extends: extendsName,
    pinNames,
    pinNumbers,
    excludeFromSim,
    inBom,
    onBoard,
    inPosFiles,
    duplicatePinNumbersAreJumpers,
    embeddedFonts,
    properties,
    graphics,
    pins,
    units,
    unknownEntries: collectUnknownEntries(list, SYMBOL_KNOWN),
    source: list
  });
}

// unit 层只收集可绘制图元和 pin，不重复承载库级/符号级配置。
// 后续 IR 会把顶层图元也规范化成 unit，方便 renderer 使用统一路径遍历。
/**
 * 解析嵌套 unit `symbol` 节点，专注收集可绘制图元与引脚。
 */
function parseSymbolUnit(list: SExprList): KicadSymbolUnitAst {
  const name = atomValue(list.items[1]);
  if (!name) {
    throw new SExprParseError('KiCad nested symbol is missing a name', list.span.start);
  }

  const graphics: KicadGraphicItemAst[] = [];
  const pins: KicadPinAst[] = [];

  for (const child of childLists(list)) {
    switch (listHead(child)) {
      case 'rectangle':
      case 'polyline':
      case 'circle':
      case 'arc':
      case 'bezier':
      case 'text':
        graphics.push(parseGraphic(child));
        break;
      case 'pin':
        pins.push(parsePin(child));
        break;
    }
  }

  return {
    name,
    graphics,
    pins,
    unknownEntries: collectUnknownEntries(list, UNIT_KNOWN),
    source: list
  };
}

/**
 * 解析 KiCad property 的键值、位置、可见性和文本效果。
 */
function parseProperty(list: SExprList): KicadPropertyAst {
  const key = atomValue(list.items[1]);
  const value = atomValue(list.items[2]);
  if (key === undefined || value === undefined) {
    throw new SExprParseError('KiCad property requires key and value', list.span.start);
  }

  const at = firstChildList(list, 'at');
  const effects = firstChildList(list, 'effects');

  return withOptional({
    key,
    value,
    at: at ? parseAt(at) : undefined,
    showName: optionalBooleanChild(list, 'show_name'),
    doNotAutoplace: optionalBooleanChild(list, 'do_not_autoplace'),
    hidden: optionalBooleanOrFlagChild(list, 'hide'),
    effects: effects ? parseTextEffects(effects) : undefined,
    unknownEntries: collectUnknownEntries(list, PROPERTY_KNOWN),
    source: list
  });
}

// 图元解析只把 KiCad 几何和样式字段转成强类型 AST。
// 坐标换算、视口缩放、Y 轴翻转属于 renderer/layout 层，不能在 parser 中提前混入。
/**
 * 解析 KiCad 图元列表为 AST，并把几何字段保持在原始 mm 坐标系。
 */
function parseGraphic(list: SExprList): KicadGraphicItemAst {
  const kind = listHead(list);
  const strokeList = firstChildList(list, 'stroke');
  const fillList = firstChildList(list, 'fill');
  const effectsList = firstChildList(list, 'effects');
  const common = {
    stroke: strokeList ? parseStroke(strokeList) : undefined,
    fill: fillList ? parseFill(fillList) : undefined,
    effects: effectsList ? parseTextEffects(effectsList) : undefined,
    unknownEntries: collectUnknownEntries(list, GRAPHIC_KNOWN),
    source: list
  };

  switch (kind) {
    case 'rectangle':
      return withOptional({
        kind,
        start: maybePointChild(list, 'start'),
        end: maybePointChild(list, 'end'),
        ...common
      });
    case 'polyline': {
      const polylinePts = firstChildList(list, 'pts');
      return withOptional({
        kind,
        points: polylinePts ? parsePts(polylinePts) : [],
        ...common
      });
    }
    case 'circle': {
      const radius = firstChildList(list, 'radius');
      return withOptional({
        kind,
        center: maybePointChild(list, 'center'),
        radius: radius ? numberValue(radius.items[1]) : undefined,
        ...common
      });
    }
    case 'arc':
      return withOptional({
        kind,
        start: maybePointChild(list, 'start'),
        mid: maybePointChild(list, 'mid'),
        end: maybePointChild(list, 'end'),
        ...common
      });
    case 'bezier': {
      const bezierPts = firstChildList(list, 'pts');
      return withOptional({
        kind,
        points: bezierPts ? parsePts(bezierPts) : [],
        ...common
      });
    }
    case 'text': {
      const at = firstChildList(list, 'at');
      return withOptional({
        kind,
        value: atomValue(list.items[1]) ?? '',
        at: at ? parseAt(at) : undefined,
        ...common
      });
    }
    default:
      throw new SExprParseError(`Unsupported graphic item ${kind ?? '<unknown>'}`, list.span.start);
  }
}

// pin 的 KiCad 语义由连接点 `at`、长度、旋转角、电气类型和编号/名称共同决定。
// 这里保留原始 mm 坐标；实际 pin 终点由布局层通过 `pinEndPoint` 统一计算。
/**
 * 解析 KiCad pin 的电气类型、图形样式、位置、长度和显示文本。
 */
function parsePin(list: SExprList): KicadPinAst {
  const electricalType = atomValue(list.items[1]);
  const graphicStyle = atomValue(list.items[2]);
  if (!electricalType || !graphicStyle) {
    throw new SExprParseError('KiCad pin requires electrical type and graphical style', list.span.start);
  }

  const at = firstChildList(list, 'at');
  const length = firstChildList(list, 'length');
  const name = parsePinText(firstChildList(list, 'name'));
  const number = parsePinText(firstChildList(list, 'number'));

  return withOptional({
    electricalType,
    graphicStyle,
    at: at ? parseAt(at) : undefined,
    length: length ? numberValue(length.items[1]) : undefined,
    hidden: optionalBooleanOrFlagChild(list, 'hide'),
    name: name?.value,
    nameEffects: name?.effects,
    number: number?.value,
    numberEffects: number?.effects,
    unknownEntries: collectUnknownEntries(list, PIN_KNOWN),
    source: list
  });
}

/**
 * 解析 pin 的 name/number 子节点，文本效果缺失时只返回值本身。
 */
function parsePinText(list: SExprList | undefined): { value: string; effects?: TextEffects } | undefined {
  if (!list) {
    return undefined;
  }
  const effects = firstChildList(list, 'effects');
  return withOptional({
    value: atomValue(list.items[1]) ?? '',
    effects: effects ? parseTextEffects(effects) : undefined
  });
}

/**
 * 读取可选点子字段，缺失时返回 undefined 以保留 KiCad 宽松输入。
 */
function maybePointChild(list: SExprList, head: string) {
  const child = firstChildList(list, head);
  return child ? parsePoint(child) : undefined;
}
