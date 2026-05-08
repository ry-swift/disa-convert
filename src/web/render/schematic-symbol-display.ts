import type { PropertyIR, SchematicSymbolInstanceIR, SymbolIR } from '../../kicad/index.js';

/**
 * 计算 schematic 渲染层可见属性文本。这里只改变显示投影，不修改 IR 和 KiCad 导出语义。
 */
export function visibleSchematicPropertyValue(
  property: PropertyIR,
  instance: SchematicSymbolInstanceIR,
  symbol: SymbolIR | undefined
): string {
  if (property.key !== 'Reference') {
    return property.value;
  }

  return visibleSchematicReference(property.value, instance, symbol);
}

/**
 * KiCad 对多单元器件的 Reference 会按当前 unit 追加 A/B/C 后缀。
 */
export function visibleSchematicReference(
  reference: string,
  instance: Pick<SchematicSymbolInstanceIR, 'unit'>,
  symbol: SymbolIR | undefined
): string {
  if (!symbol || instance.unit === undefined || !hasMultiplePositiveUnits(symbol)) {
    return reference;
  }

  const suffix = unitIndexToLetters(instance.unit);
  if (!suffix || (reference.endsWith(suffix) && /[0-9][A-Z]+$/u.test(reference))) {
    return reference;
  }

  return `${reference}${suffix}`;
}

function hasMultiplePositiveUnits(symbol: SymbolIR): boolean {
  const units = new Set<number>();
  for (const unit of symbol.units) {
    const selector = parseSymbolUnitSelector(symbol.name, unit.name);
    if (selector && selector.unit > 0) {
      units.add(selector.unit);
    }
  }

  return units.size > 1;
}

function parseSymbolUnitSelector(
  symbolName: string,
  unitName: string
): { readonly unit: number; readonly bodyStyle: number } | undefined {
  const match = /^(.*)_([0-9]+)_([0-9]+)$/u.exec(unitName);
  if (!match) {
    return undefined;
  }

  const [, unitBaseName, unitRaw, bodyStyleRaw] = match;
  if (!unitBaseName || !matchesSymbolUnitBaseName(symbolName, unitBaseName)) {
    return undefined;
  }

  return {
    unit: Number(unitRaw),
    bodyStyle: Number(bodyStyleRaw)
  };
}

function matchesSymbolUnitBaseName(symbolName: string, unitBaseName: string): boolean {
  const librarySeparatorIndex = symbolName.lastIndexOf(':');
  const localSymbolName = librarySeparatorIndex >= 0
    ? symbolName.slice(librarySeparatorIndex + 1)
    : symbolName;

  return unitBaseName === symbolName || unitBaseName === localSymbolName;
}

function unitIndexToLetters(unit: number): string | undefined {
  if (!Number.isInteger(unit) || unit <= 0) {
    return undefined;
  }

  let index = unit;
  let suffix = '';
  while (index > 0) {
    index -= 1;
    suffix = String.fromCharCode(65 + (index % 26)) + suffix;
    index = Math.floor(index / 26);
  }

  return suffix;
}
