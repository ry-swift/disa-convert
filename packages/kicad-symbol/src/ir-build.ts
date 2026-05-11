import type {
  GraphicItemIR,
  KicadGraphicItemAst,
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
import { withOptional } from '@kicad-interop/core';
import {
  graphicId,
  pinId,
  propertyId,
  symbolIdForName,
  unitIdForName
} from './ir-ids.js';

export function toSymbolLibraryIR(library: KicadSymbolLibrary): SymbolLibraryIR {
  return withOptional({
    version: library.version,
    generator: library.generator,
    generatorVersion: library.generatorVersion,
    symbols: library.symbols.map(symbolToIR)
  });
}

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
