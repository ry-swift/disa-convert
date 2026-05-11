import type { KicadGraphicItemAst, KicadPinAst } from './types.js';

export function symbolId(name: string): string {
  return symbolIdForName(name);
}

/**
 * 编码 symbol 名称为 IR ID 前缀。
 */
export function symbolIdForName(name: string): string {
  return `symbol:${encodeIdSegment(name)}`;
}

/**
 * 根据 symbol ID 和 unit 名称生成 unit ID。
 */
export function unitId(symbolId: string, unitName: string): string {
  return unitIdForName(symbolId, unitName);
}

/**
 * 编码 unit 名称，确保名称中的路径分隔符不会破坏 ID 层级。
 */
export function unitIdForName(symbolId: string, unitName: string): string {
  return `${symbolId}/unit:${encodeIdSegment(unitName)}`;
}

/**
 * 根据属性 key 生成 property ID。
 */
export function propertyId(symbolId: string, key: string): string {
  return `${symbolId}/property:${encodeIdSegment(key)}`;
}

/**
 * 根据图元类型和导入顺序生成 graphic ID。
 */
export function graphicId(unitId: string, graphic: Pick<KicadGraphicItemAst, 'kind'>, index: number): string {
  return `${unitId}/graphic:${graphic.kind}:${index + 1}`;
}

/**
 * 根据 pin 编号和名称生成 pin ID，缺失字段使用可读占位符兜底。
 */
export function pinId(unitId: string, pin: Pick<KicadPinAst, 'number' | 'name'>): string {
  const number = pin.number ?? '<unnumbered>';
  const name = pin.name ?? '<unnamed>';
  return `${unitId}/pin:${encodeIdSegment(number)}:${encodeIdSegment(name)}`;
}

/**
 * 将坐标规整到 KiCad 兼容的四位小数，并消除负零。
 */
export function roundCoordinate(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

/**
 * 格式化坐标 atom 文本，去除无意义尾零但保留必要小数精度。
 */
export function formatCoordinate(value: number): string {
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
