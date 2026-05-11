import type {
  EditableSymbolElementPatch,
  EditableSymbolElementRef,
  GraphicItemIR,
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint,
  PinIR,
  PropertyIR,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR
} from './types.js';
import { withOptional } from '@kicad-interop/core';
import { roundCoordinate } from './ir-ids.js';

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
