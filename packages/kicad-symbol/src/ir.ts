import type { SExprAtom, SExprList, SExprNode } from '@kicad-interop/sexpr';
import type {
  EditableSymbolElementPatch,
  EditableSymbolElementRef,
  GraphicItemIR,
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint,
  KicadPinAst,
  KicadPropertyAst,
  KicadSymbolAst,
  KicadSymbolLibrary,
  KicadSymbolUnitAst,
  PinIR,
  PropertyIR,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR
} from './types.js';
import { childLists, firstChildList, listHead, withOptional } from '@kicad-interop/core';
import { parseKicadSymbolLibraryCst } from './parser.js';

const GRAPHIC_HEADS = new Set(['rectangle', 'polyline', 'circle', 'arc', 'bezier', 'text']);

// KiCad AST -> Symbol IR：
// AST 负责忠实表达文件格式，IR 负责提供 Web 端稳定、renderer 无关的业务模型。
// SVG、PixiJS、选中态、编辑命令和测试断言都应引用 IR，而不是直接依赖 CST 或 Pixi DisplayObject。
/**
 * 将 KiCad 符号库 AST 转换为 Web 端唯一业务 IR。
 *
 * @param library 已解析的 KiCad 符号库 AST。
 * @returns renderer 无关、带稳定 ID 的符号库 IR。
 */
export function toSymbolLibraryIR(library: KicadSymbolLibrary): SymbolLibraryIR {
  return withOptional({
    version: library.version,
    generator: library.generator,
    generatorVersion: library.generatorVersion,
    symbols: library.symbols.map(symbolToIR)
  });
}

// 编辑命令只返回新的 IR，不触碰 PixiJS DisplayObject 或原始 AST/CST。
// 所有坐标在写入 IR 前统一规整到四位小数，避免拖拽过程中的浮点噪声进入 `.kicad_sym`。
/**
 * 平移 IR 中被选中的符号元素。
 *
 * @param ir 当前符号库 IR。
 * @param ref 被编辑元素的稳定引用。
 * @param deltaMm 拖拽换算得到的 mm 增量。
 * @returns 平移后的新 IR；零增量时返回原 IR。
 */
export function translateSymbolElementIR(
  ir: SymbolLibraryIR,
  ref: EditableSymbolElementRef,
  deltaMm: KicadPoint
): SymbolLibraryIR {
  const delta = {
    x: roundCoordinate(deltaMm.x),
    y: roundCoordinate(deltaMm.y)
  };
  if (delta.x === 0 && delta.y === 0) {
    return ir;
  }

  return withOptional({
    version: ir.version,
    generator: ir.generator,
    generatorVersion: ir.generatorVersion,
    symbols: ir.symbols.map((symbol) => translateSymbolIR(symbol, ref, delta))
  });
}

// KiCad 风格的 Inspector 表单编辑同样只作用于 IR。
// pin 的 id 在当前编辑会话内保持稳定，即便 name/number 被修改，也能继续映射回导入时的源节点。
/**
 * 将 Inspector 表单补丁应用到指定 IR 元素。
 *
 * @param ir 当前符号库 IR。
 * @param ref 被编辑元素引用。
 * @param patch 表单增量补丁，只包含本次编辑字段。
 * @returns 应用补丁后的新 IR。
 */
export function updateSymbolElementIR(
  ir: SymbolLibraryIR,
  ref: EditableSymbolElementRef,
  patch: EditableSymbolElementPatch
): SymbolLibraryIR {
  return withOptional({
    version: ir.version,
    generator: ir.generator,
    generatorVersion: ir.generatorVersion,
    symbols: ir.symbols.map((symbol) => updateSymbolIR(symbol, ref, patch))
  });
}

// 编辑后的 IR 需要重新物化为 KiCad AST/CST，导出时才不会被旧 sourceText 覆盖。
// 这里以导入时保留的 CST 为骨架，只同步受支持元素的坐标字段，未知字段和未编辑内容保持原样。
/**
 * 将编辑后的 Symbol IR 同步回 KiCad AST/CST。
 *
 * @param baseLibrary 导入时的原始 KiCad AST，用作保留未知字段和排版的骨架。
 * @param editedIR 当前 Web 编辑态 IR。
 * @returns 可交给 serializer 导出的 KiCad 符号库 AST。
 */
export function materializeKicadSymbolLibraryFromIR(
  baseLibrary: KicadSymbolLibrary,
  editedIR: SymbolLibraryIR
): KicadSymbolLibrary {
  const source = cloneListWithoutSourceText(baseLibrary.source);
  const editedSymbols = new Map(editedIR.symbols.map((symbol) => [symbol.id, symbol]));
  const symbolLists = directChildLists(source, 'symbol');

  baseLibrary.symbols.forEach((baseSymbol, index) => {
    const sourceSymbol = symbolLists[index];
    const editedSymbol = editedSymbols.get(symbolId(baseSymbol.name));
    if (sourceSymbol && editedSymbol) {
      materializeSymbolSource(sourceSymbol, baseSymbol, editedSymbol);
    }
  });

  return parseKicadSymbolLibraryCst(source);
}

/**
 * 更新单个 symbol 下所有可编辑子元素，未命中的元素保持引用语义不变。
 */
function updateSymbolIR(symbol: SymbolIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): SymbolIR {
  return withOptional({
    id: symbol.id,
    name: symbol.name,
    extends: symbol.extends,
    properties: symbol.properties.map((property) => updatePropertyIR(property, ref, patch)),
    units: symbol.units.map((unit) => updateUnitIR(unit, ref, patch)),
    pinNames: symbol.pinNames,
    pinNumbers: symbol.pinNumbers
  });
}

/**
 * 根据属性引用更新 property value，避免属性 key 或坐标被表单编辑误改。
 */
function updatePropertyIR(property: PropertyIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): PropertyIR {
  if (ref.kind !== 'property' || ref.id !== property.id || patch.value === undefined) {
    return property;
  }

  return {
    ...property,
    value: patch.value
  };
}

/**
 * 更新 unit 内的图元与 pin，unit 本身只作为结构边界保留。
 */
function updateUnitIR(unit: SymbolUnitIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): SymbolUnitIR {
  return {
    id: unit.id,
    name: unit.name,
    graphics: unit.graphics.map((graphic) => updateGraphicIR(graphic, ref, patch)),
    pins: unit.pins.map((pin) => updatePinIR(pin, ref, patch))
  };
}

/**
 * 将图元表单补丁写入图元 AST 投影，未选中图元直接返回原值。
 */
function updateGraphicIR(graphic: GraphicItemIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): GraphicItemIR {
  if (ref.kind !== 'graphic' || ref.id !== graphic.id) {
    return graphic;
  }

  return {
    ...graphic,
    ast: updateGraphicAst(graphic.ast, patch)
  };
}

/**
 * 更新图元 AST 中当前 UI 支持的字段，文本图元额外允许修改 value。
 */
function updateGraphicAst(ast: KicadGraphicItemAst, patch: EditableSymbolElementPatch): KicadGraphicItemAst {
  const stroke = updateStrokeStyle(ast.stroke, patch);
  if (ast.kind === 'text') {
    return withOptional({
      ...ast,
      value: patch.value ?? ast.value,
      stroke
    });
  }

  return withOptional({
    ...ast,
    stroke
  });
}

/**
 * 更新 stroke 宽度并限制为非负四位小数，避免非法线宽进入导出结果。
 */
function updateStrokeStyle(
  stroke: KicadGraphicItemAst['stroke'],
  patch: EditableSymbolElementPatch
): KicadGraphicItemAst['stroke'] {
  if (patch.strokeWidth === undefined || !Number.isFinite(patch.strokeWidth)) {
    return stroke;
  }

  return {
    ...(stroke ?? { unknownEntries: [] }),
    width: Math.max(0, roundCoordinate(patch.strokeWidth))
  };
}

/**
 * 更新 pin 的可编辑字段；长度使用非负 mm 并规整到四位小数。
 */
function updatePinIR(pin: PinIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): PinIR {
  if (ref.kind !== 'pin' || ref.id !== pin.id) {
    return pin;
  }

  const nextLength = patch.pinLength !== undefined && Number.isFinite(patch.pinLength)
    ? Math.max(0, roundCoordinate(patch.pinLength))
    : pin.length;

  return withOptional({
    ...pin,
    electricalType: patch.electricalType ?? pin.electricalType,
    graphicStyle: patch.graphicStyle ?? pin.graphicStyle,
    length: nextLength,
    hidden: patch.hidden ?? pin.hidden,
    name: patch.pinName ?? pin.name,
    number: patch.pinNumber ?? pin.number
  });
}

/**
 * 对 symbol 下的目标元素执行 mm 坐标平移。
 */
function translateSymbolIR(symbol: SymbolIR, ref: EditableSymbolElementRef, delta: KicadPoint): SymbolIR {
  return withOptional({
    id: symbol.id,
    name: symbol.name,
    extends: symbol.extends,
    properties: symbol.properties.map((property) => translatePropertyIR(property, ref, delta)),
    units: symbol.units.map((unit) => translateUnitIR(unit, ref, delta)),
    pinNames: symbol.pinNames,
    pinNumbers: symbol.pinNumbers
  });
}

/**
 * 平移 property 的 `at` 坐标，隐藏或无坐标属性保持不变。
 */
function translatePropertyIR(property: PropertyIR, ref: EditableSymbolElementRef, delta: KicadPoint): PropertyIR {
  if (ref.kind !== 'property' || ref.id !== property.id || !property.at) {
    return property;
  }

  return withOptional({
    ...property,
    at: translateAt(property.at, delta)
  });
}

/**
 * 平移 unit 内可交互元素，unit 名称与 ID 不参与几何变换。
 */
function translateUnitIR(unit: SymbolUnitIR, ref: EditableSymbolElementRef, delta: KicadPoint): SymbolUnitIR {
  return {
    id: unit.id,
    name: unit.name,
    graphics: unit.graphics.map((graphic) => translateGraphicIR(graphic, ref, delta)),
    pins: unit.pins.map((pin) => translatePinIR(pin, ref, delta))
  };
}

/**
 * 平移被选中的图元 AST。
 */
function translateGraphicIR(graphic: GraphicItemIR, ref: EditableSymbolElementRef, delta: KicadPoint): GraphicItemIR {
  if (ref.kind !== 'graphic' || ref.id !== graphic.id) {
    return graphic;
  }

  return {
    ...graphic,
    ast: translateGraphicAst(graphic.ast, delta)
  };
}

/**
 * 平移被选中的 pin 放置点，pin 缺失 `at` 时保持原样。
 */
function translatePinIR(pin: PinIR, ref: EditableSymbolElementRef, delta: KicadPoint): PinIR {
  if (ref.kind !== 'pin' || ref.id !== pin.id || !pin.at) {
    return pin;
  }

  return withOptional({
    ...pin,
    at: translateAt(pin.at, delta)
  });
}

/**
 * 按图元种类平移所有几何控制点或文本放置点。
 */
function translateGraphicAst(ast: KicadGraphicItemAst, delta: KicadPoint): KicadGraphicItemAst {
  switch (ast.kind) {
    case 'rectangle':
      return withOptional({
        ...ast,
        start: translateOptionalPoint(ast.start, delta),
        end: translateOptionalPoint(ast.end, delta)
      });
    case 'polyline':
      return {
        ...ast,
        points: ast.points.map((point) => translatePoint(point, delta))
      };
    case 'circle':
      return withOptional({
        ...ast,
        center: translateOptionalPoint(ast.center, delta)
      });
    case 'arc':
      return withOptional({
        ...ast,
        start: translateOptionalPoint(ast.start, delta),
        mid: translateOptionalPoint(ast.mid, delta),
        end: translateOptionalPoint(ast.end, delta)
      });
    case 'bezier':
      return {
        ...ast,
        points: ast.points.map((point) => translatePoint(point, delta))
      };
    case 'text':
      return withOptional({
        ...ast,
        at: ast.at ? translateAt(ast.at, delta) : undefined
      });
  }
}

/**
 * 平移包含旋转角的 KiCad `at` 点，仅修改 x/y 坐标。
 */
function translateAt(at: KicadAt, delta: KicadPoint): KicadAt {
  return {
    ...at,
    ...translatePoint(at, delta)
  };
}

/**
 * 平移可选点；缺失点不自动创建，避免改变原 KiCad 语义。
 */
function translateOptionalPoint(point: KicadPoint | undefined, delta: KicadPoint): KicadPoint | undefined {
  return point ? translatePoint(point, delta) : undefined;
}

/**
 * 平移二维点并将结果规整为 KiCad 导出精度。
 */
function translatePoint(point: KicadPoint, delta: KicadPoint): KicadPoint {
  return {
    x: roundCoordinate(point.x + delta.x),
    y: roundCoordinate(point.y + delta.y)
  };
}

/**
 * 将 edited IR 的属性、图元和 pin 变更同步回对应 symbol CST。
 */
function materializeSymbolSource(source: SExprList, baseSymbol: KicadSymbolAst, editedSymbol: SymbolIR): void {
  const currentSymbolId = symbolId(baseSymbol.name);
  const propertyLists = directChildLists(source, 'property');
  baseSymbol.properties.forEach((baseProperty, index) => {
    const propertySource = propertyLists[index];
    const editedProperty = editedSymbol.properties.find((property) => property.id === propertyId(currentSymbolId, baseProperty.key));
    if (propertySource && editedProperty) {
      writeStringAtom(propertySource, 2, editedProperty.value);
      updatePointChild(propertySource, 'at', editedProperty.at);
    }
  });

  const topLevelUnit = editedSymbol.units.find((unit) => unit.id === unitId(currentSymbolId, baseSymbol.name));
  if (topLevelUnit) {
    materializeUnitContents(source, currentSymbolId, baseSymbol.name, baseSymbol, topLevelUnit);
  }

  const unitLists = directChildLists(source, 'symbol');
  baseSymbol.units.forEach((baseUnit, index) => {
    const unitSource = unitLists[index];
    const editedUnit = editedSymbol.units.find((unit) => unit.id === unitId(currentSymbolId, baseUnit.name));
    if (unitSource && editedUnit) {
      materializeUnitContents(unitSource, currentSymbolId, baseUnit.name, baseUnit, editedUnit);
    }
  });
}

/**
 * 同步一个 unit 的图元和 pin 内容，依赖导入时 AST 顺序定位原 CST 子列表。
 */
function materializeUnitContents(
  source: SExprList,
  currentSymbolId: string,
  unitName: string,
  baseUnit: Pick<KicadSymbolUnitAst, 'graphics' | 'pins'>,
  editedUnit: SymbolUnitIR
): void {
  const currentUnitId = unitId(currentSymbolId, unitName);
  const graphicLists = childLists(source).filter((child) => {
    const head = listHead(child);
    return head !== undefined && GRAPHIC_HEADS.has(head);
  });

  baseUnit.graphics.forEach((baseGraphic, index) => {
    const graphicSource = graphicLists[index];
    const editedGraphic = editedUnit.graphics.find((graphic) => graphic.id === graphicId(currentUnitId, baseGraphic, index));
    if (graphicSource && editedGraphic) {
      updateGraphicSource(graphicSource, editedGraphic.ast);
    }
  });

  const pinLists = directChildLists(source, 'pin');
  baseUnit.pins.forEach((basePin, index) => {
    const pinSource = pinLists[index];
    const editedPin = editedUnit.pins.find((pin) => pin.id === pinId(currentUnitId, basePin));
    if (pinSource && editedPin) {
      updatePinSource(pinSource, editedPin);
    }
  });
}

/**
 * 根据图元类型把可编辑几何字段写回原 CST 节点。
 */
function updateGraphicSource(source: SExprList, graphic: KicadGraphicItemAst): void {
  updateStrokeChild(source, graphic.stroke?.width);
  switch (graphic.kind) {
    case 'rectangle':
      updatePointChild(source, 'start', graphic.start);
      updatePointChild(source, 'end', graphic.end);
      break;
    case 'polyline':
    case 'bezier':
      updatePtsChild(source, graphic.points);
      break;
    case 'circle':
      updatePointChild(source, 'center', graphic.center);
      break;
    case 'arc':
      updatePointChild(source, 'start', graphic.start);
      updatePointChild(source, 'mid', graphic.mid);
      updatePointChild(source, 'end', graphic.end);
      break;
    case 'text':
      writeStringAtom(source, 1, graphic.value);
      updatePointChild(source, 'at', graphic.at);
      break;
  }
}

/**
 * 把 pin IR 的电气类型、样式、坐标、长度和文本写回 pin CST。
 */
function updatePinSource(source: SExprList, pin: PinIR): void {
  writeSymbolAtom(source, 1, pin.electricalType);
  writeSymbolAtom(source, 2, pin.graphicStyle);
  updatePointChild(source, 'at', pin.at);
  updateNumberChild(source, 'length', pin.length);
  updateBooleanChild(source, 'hide', pin.hidden);
  updateTextChild(source, 'name', pin.name);
  updateTextChild(source, 'number', pin.number);
}

/**
 * 更新或补建 stroke width；新增 stroke 时使用 KiCad default 线型兜底。
 */
function updateStrokeChild(source: SExprList, width: number | undefined): void {
  if (width === undefined || !Number.isFinite(width)) {
    return;
  }

  let stroke = firstChildList(source, 'stroke');
  if (!stroke) {
    stroke = createList(source, [
      createSymbolAtom(source, 'stroke'),
      createList(source, [createSymbolAtom(source, 'width'), createNumberAtom(source, width)]),
      createList(source, [createSymbolAtom(source, 'type'), createSymbolAtom(source, 'default')])
    ]);
    source.items.push(stroke);
    return;
  }

  updateNumberChild(stroke, 'width', width);
}

/**
 * 按现有 `(xy ...)` 子列表顺序更新 polyline/bezier 控制点。
 */
function updatePtsChild(source: SExprList, points: readonly KicadPoint[]): void {
  const pts = firstChildList(source, 'pts');
  if (!pts) {
    return;
  }

  const xyLists = directChildLists(pts, 'xy');
  points.forEach((point, index) => {
    const xy = xyLists[index];
    if (xy) {
      updatePointList(xy, point);
    }
  });
}

/**
 * 更新或补建数值子字段，undefined 与非有限数值会被忽略。
 */
function updateNumberChild(source: SExprList, head: string, value: number | undefined): void {
  if (value === undefined || !Number.isFinite(value)) {
    return;
  }

  const child = firstChildList(source, head);
  if (child) {
    writeNumberAtom(child, 1, value);
    return;
  }

  source.items.push(createList(source, [createSymbolAtom(source, head), createNumberAtom(source, value)]));
}

/**
 * 更新布尔子字段；缺失字段只在值为 true 时补建，避免为 false 写入额外节点。
 */
function updateBooleanChild(source: SExprList, head: string, value: boolean | undefined): void {
  if (value === undefined) {
    return;
  }

  const child = firstChildList(source, head);
  if (child) {
    writeBooleanAtom(child, 1, value);
    return;
  }

  if (value) {
    source.items.push(createList(source, [createSymbolAtom(source, head), createBooleanAtom(source, value)]));
  }
}

/**
 * 更新或补建字符串子字段，主要用于 property 和 pin 文本。
 */
function updateTextChild(source: SExprList, head: string, value: string | undefined): void {
  if (value === undefined) {
    return;
  }

  const child = firstChildList(source, head);
  if (child) {
    writeStringAtom(child, 1, value);
    return;
  }

  source.items.push(createList(source, [createSymbolAtom(source, head), createStringAtom(source, value)]));
}

/**
 * 更新已存在的点子字段；不会自动创建缺失点，避免改变 KiCad 节点结构。
 */
function updatePointChild(source: SExprList, head: string, point: KicadPoint | undefined): void {
  const pointList = firstChildList(source, head);
  if (!pointList || !point) {
    return;
  }
  updatePointList(pointList, point);
}

/**
 * 将二维点写入列表的第 1、2 个 atom。
 */
function updatePointList(list: SExprList, point: KicadPoint): void {
  writeNumberAtom(list, 1, point.x);
  writeNumberAtom(list, 2, point.y);
}

/**
 * 在指定位置写入数值 atom，并按 KiCad 坐标精度生成 raw 文本。
 */
function writeNumberAtom(list: SExprList, index: number, value: number): void {
  list.items[index] = createNumberAtom(list, value, list.items[index]);
}

/**
 * 在指定位置写入字符串 atom。
 */
function writeStringAtom(list: SExprList, index: number, value: string): void {
  list.items[index] = createStringAtom(list, value, list.items[index]);
}

/**
 * 在指定位置写入 symbol atom。
 */
function writeSymbolAtom(list: SExprList, index: number, value: string): void {
  list.items[index] = createSymbolAtom(list, value, list.items[index]);
}

/**
 * 在指定位置写入 KiCad `yes`/`no` 布尔 atom。
 */
function writeBooleanAtom(list: SExprList, index: number, value: boolean): void {
  list.items[index] = createBooleanAtom(list, value, list.items[index]);
}

/**
 * 创建数值 atom，raw/value 均使用最多四位小数的 KiCad 坐标格式。
 */
function createNumberAtom(list: SExprList, value: number, previous?: SExprNode): SExprAtom {
  const raw = formatCoordinate(value);
  const span = previous?.span ?? list.span;
  return {
    kind: 'atom',
    atomType: 'number',
    value: raw,
    raw,
    span
  };
}

/**
 * 创建字符串 atom，span 优先复用被替换节点以保留诊断位置。
 */
function createStringAtom(list: SExprList, value: string, previous?: SExprNode): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'string',
    value,
    raw: value,
    span: previous?.span ?? list.span
  };
}

/**
 * 创建 symbol atom，通常用于 KiCad 字段名、线型和电气类型。
 */
function createSymbolAtom(list: SExprList, value: string, previous?: SExprNode): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'symbol',
    value,
    raw: value,
    span: previous?.span ?? list.span
  };
}

/**
 * 创建 KiCad 布尔 atom，将 true/false 映射为 `yes`/`no`。
 */
function createBooleanAtom(list: SExprList, value: boolean, previous?: SExprNode): SExprAtom {
  return createSymbolAtom(list, value ? 'yes' : 'no', previous);
}

/**
 * 创建新的 S-expression 列表，span 继承父列表以保持错误定位可用。
 */
function createList(parent: SExprList, items: SExprNode[]): SExprList {
  return {
    kind: 'list',
    items,
    span: parent.span
  };
}

/**
 * 深拷贝列表但移除 sourceText，避免编辑后序列化仍返回旧原文。
 */
function cloneListWithoutSourceText(list: SExprList): SExprList {
  return {
    kind: 'list',
    items: list.items.map(cloneNode),
    span: list.span
  };
}

/**
 * 深拷贝 atom/list 节点，供物化流程在可变 CST 副本上工作。
 */
function cloneNode(node: SExprNode): SExprNode {
  if (node.kind === 'atom') {
    return { ...node };
  }
  return cloneListWithoutSourceText(node);
}

/**
 * 查找指定 head 的直属子列表，限定在当前层级以避免误匹配嵌套 unit。
 */
function directChildLists(list: SExprList, head: string): SExprList[] {
  return childLists(list).filter((child) => listHead(child) === head);
}

/**
 * 将 KiCad symbol AST 转为 Web 端业务 IR。
 */
function symbolToIR(symbol: KicadSymbolAst): SymbolIR {
  const symbolId = symbolIdForName(symbol.name);
  // KiCad 允许部分图元/pin 直接挂在顶层 symbol 上；IR 统一把它们提升为一个虚拟 unit，
  // 这样 renderer 只需要遍历 `symbol.units`，不用为顶层和嵌套 unit 分两套逻辑。
  const topLevelUnits = symbol.graphics.length > 0 || symbol.pins.length > 0
    ? [unitToIR(symbolId, symbol.name, { name: symbol.name, graphics: symbol.graphics, pins: symbol.pins })]
    : [];

  return withOptional({
    id: symbolId,
    name: symbol.name,
    extends: symbol.extends,
    properties: symbol.properties.map((property): PropertyIR => withOptional({
      id: propertyId(symbolId, property.key),
      key: property.key,
      value: property.value,
      at: property.at,
      hidden: effectivePropertyHidden(property),
      effects: property.effects
    })),
    units: [...topLevelUnits, ...symbol.units.map((unit) => unitToIR(symbolId, unit.name, unit))],
    pinNames: symbol.pinNames,
    pinNumbers: symbol.pinNumbers
  });
}

/**
 * KiCad/GSch 属性可见性可能写在 property 级 `hide`，也可能写在 `effects hide`。
 * IR 统一暴露有效隐藏状态，避免 Web 侧各 renderer 重复理解文件方言差异。
 */
function effectivePropertyHidden(property: KicadPropertyAst): boolean | undefined {
  if (property.hidden === true || property.effects?.hidden === true) {
    return true;
  }
  return property.hidden;
}

// unit 是 renderer 的主要遍历边界：一个 unit 下包含一组图元和引脚。
// ID 中带上 symbol/unit 名称，便于后续跨 SVG、PixiJS、编辑器命令和测试快照稳定定位同一对象。
/**
 * 转换一个 symbol unit，并为图元、pin 生成跨 renderer 稳定 ID。
 */
function unitToIR(
  symbolId: string,
  unitName: string,
  unit: Pick<KicadSymbolUnitAst, 'graphics' | 'pins'> & { readonly name: string }
): SymbolUnitIR {
  const unitId = unitIdForName(symbolId, unitName);
  return {
    id: unitId,
    name: unit.name,
    graphics: unit.graphics.map((graphic, index) => graphicToIR(unitId, graphic, index)),
    pins: unit.pins.map((pin) => pinToIR(unitId, pin))
  };
}

// 图形 IR 暂时保留原始 AST 引用，确保当前阶段不丢 KiCad 语义。
// 后续如果引入可编辑几何模型，应从 IR 命令显式更新，再派生回 KiCad AST/CST。
/**
 * 转换单个图元，保留原始 AST 作为 KiCad 语义源。
 */
function graphicToIR(unitId: string, graphic: KicadGraphicItemAst, index: number): GraphicItemIR {
  return {
    id: graphicId(unitId, graphic, index),
    kind: graphic.kind,
    ast: graphic
  };
}

// pin ID 同时包含编号和名称，能覆盖常规符号里“编号唯一”和复杂符号里“同编号多引脚”的定位需求。
/**
 * 转换单个 pin，并把编号/名称纳入 ID 以提升定位稳定性。
 */
function pinToIR(unitId: string, pin: KicadPinAst): PinIR {
  return withOptional({
    id: pinId(unitId, pin),
    electricalType: pin.electricalType,
    graphicStyle: pin.graphicStyle,
    at: pin.at,
    length: pin.length,
    hidden: pin.hidden,
    name: pin.name,
    number: pin.number,
    nameEffects: pin.nameEffects,
    numberEffects: pin.numberEffects
  });
}

/**
 * 根据 symbol 名称生成符号 ID。
 */
function symbolId(name: string): string {
  return symbolIdForName(name);
}

/**
 * 编码 symbol 名称为 IR ID 前缀。
 */
function symbolIdForName(name: string): string {
  return `symbol:${encodeIdSegment(name)}`;
}

/**
 * 根据 symbol ID 和 unit 名称生成 unit ID。
 */
function unitId(symbolId: string, unitName: string): string {
  return unitIdForName(symbolId, unitName);
}

/**
 * 编码 unit 名称，确保名称中的路径分隔符不会破坏 ID 层级。
 */
function unitIdForName(symbolId: string, unitName: string): string {
  return `${symbolId}/unit:${encodeIdSegment(unitName)}`;
}

/**
 * 根据属性 key 生成 property ID。
 */
function propertyId(symbolId: string, key: string): string {
  return `${symbolId}/property:${encodeIdSegment(key)}`;
}

/**
 * 根据图元类型和导入顺序生成 graphic ID。
 */
function graphicId(unitId: string, graphic: Pick<KicadGraphicItemAst, 'kind'>, index: number): string {
  return `${unitId}/graphic:${graphic.kind}:${index + 1}`;
}

/**
 * 根据 pin 编号和名称生成 pin ID，缺失字段使用可读占位符兜底。
 */
function pinId(unitId: string, pin: Pick<KicadPinAst, 'number' | 'name'>): string {
  const number = pin.number ?? '<unnumbered>';
  const name = pin.name ?? '<unnamed>';
  return `${unitId}/pin:${encodeIdSegment(number)}:${encodeIdSegment(name)}`;
}

/**
 * 将坐标规整到 KiCad 兼容的四位小数，并消除负零。
 */
function roundCoordinate(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

/**
 * 格式化坐标 atom 文本，去除无意义尾零但保留必要小数精度。
 */
function formatCoordinate(value: number): string {
  const rounded = roundCoordinate(value);
  if (Number.isInteger(rounded)) {
    return String(rounded);
  }
  return rounded.toFixed(4).replace(/0+$/, '').replace(/\.$/, '');
}

/**
 * 对 ID 片段中的 `/` 做百分号编码，避免与层级分隔符冲突。
 */
function encodeIdSegment(segment: string): string {
  return segment.replaceAll('/', '%2F');
}
