import type { SExprAtom, SExprList, SExprNode } from '@kicad-interop/sexpr';
import type {
  KicadGraphicItemAst,
  KicadPoint,
  KicadSymbolAst,
  KicadSymbolLibrary,
  KicadSymbolUnitAst,
  PinIR,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR
} from './types.js';
import { childLists, firstChildList, listHead } from '@kicad-interop/core';
import { parseKicadSymbolLibraryCst } from './parser.js';
import {
  formatCoordinate,
  graphicId,
  pinId,
  propertyId,
  roundCoordinate,
  symbolId,
  unitId
} from './ir-ids.js';

const GRAPHIC_HEADS = new Set(['rectangle', 'polyline', 'circle', 'arc', 'bezier', 'text']);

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
