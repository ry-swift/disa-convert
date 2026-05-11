import type { KicadAt, KicadPoint } from '@kicad-interop/core';
import type { SymbolIR, SymbolUnitIR } from '@kicad-interop/symbol';
import type { SchematicSymbolInstanceIR } from './schematic-types.js';
import type {
  SchematicNetGraphLabelRef,
  SchematicNetGraphNode,
  SchematicNetGraphPinRef,
  SchematicNetGraphSheetPinRef
} from './schematic-netgraph-types.js';

const COORDINATE_PRECISION = 4;
const POINT_ON_SEGMENT_EPSILON = 1e-4;

export function deriveNetName(labels: readonly SchematicNetGraphLabelRef[]): string | undefined {
  const names = uniqueNetLabelNames(labels);
  return names.length === 1 ? names[0] : undefined;
}

export function uniqueNetLabelNames(labels: readonly SchematicNetGraphLabelRef[]): readonly string[] {
  return [...new Set(labels.map((label) => label.text.trim()).filter(Boolean))].sort();
}

export function selectNetGraphSymbolUnits(
  symbol: SymbolIR,
  instance: Pick<SchematicSymbolInstanceIR, 'unit' | 'bodyStyle'>
): readonly SymbolUnitIR[] {
  const targetUnit = normalizedSelector(instance.unit);
  const targetBodyStyle = normalizedSelector(instance.bodyStyle);
  const selectedUnits = symbol.units.filter((unit) => {
    if (unit.name === symbol.name) {
      return true;
    }

    const selector = parseSchematicSymbolUnitSelector(symbol.name, unit.name);
    if (!selector) {
      return true;
    }

    const unitMatches = targetUnit === undefined || selector.unit === 0 || selector.unit === targetUnit;
    const bodyStyleMatches = targetBodyStyle === undefined || selector.bodyStyle === 0 || selector.bodyStyle === targetBodyStyle;
    return unitMatches && bodyStyleMatches;
  });

  return selectedUnits.length > 0 ? selectedUnits : symbol.units;
}

function parseSchematicSymbolUnitSelector(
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

function normalizedSelector(value: number | undefined): number | undefined {
  return value !== undefined && Number.isInteger(value) && value >= 0 ? value : undefined;
}

export function transformSchematicLocalPoint(point: KicadPoint, at: KicadAt | undefined): KicadPoint {
  if (!at) {
    return point;
  }

  // NetGraph 必须和 schematic 渲染使用同一投影：局部 Y 轴翻到页面方向后，实例旋转取负值。
  const radians = (-at.rotation * Math.PI) / 180;
  const cos = Math.cos(radians);
  const sin = Math.sin(radians);
  const pageLocal = {
    x: point.x,
    y: -point.y
  };

  return {
    x: at.x + pageLocal.x * cos - pageLocal.y * sin,
    y: at.y + pageLocal.x * sin + pageLocal.y * cos
  };
}

export function pointIsOnSegment(point: KicadPoint, start: KicadPoint, end: KicadPoint): boolean {
  const segmentX = end.x - start.x;
  const segmentY = end.y - start.y;
  const pointX = point.x - start.x;
  const pointY = point.y - start.y;
  const cross = segmentX * pointY - segmentY * pointX;
  if (Math.abs(cross) > POINT_ON_SEGMENT_EPSILON) {
    return false;
  }

  const dot = pointX * segmentX + pointY * segmentY;
  if (dot < -POINT_ON_SEGMENT_EPSILON) {
    return false;
  }

  const squaredLength = segmentX * segmentX + segmentY * segmentY;
  return dot <= squaredLength + POINT_ON_SEGMENT_EPSILON;
}

export function coordinateKey(point: KicadPoint): string {
  const normalized = normalizePoint(point);
  return `${normalized.x},${normalized.y}`;
}

export function normalizePoint(point: KicadPoint): KicadPoint {
  return {
    x: roundCoordinate(point.x),
    y: roundCoordinate(point.y)
  };
}

function roundCoordinate(value: number): number {
  const rounded = Number(value.toFixed(COORDINATE_PRECISION));
  return Object.is(rounded, -0) ? 0 : rounded;
}

export function groupSortKey(nodes: readonly SchematicNetGraphNode[], nodeIndexes: readonly number[]): string {
  return nodeIndexes
    .map((nodeIndex) => nodes[nodeIndex])
    .filter((node): node is SchematicNetGraphNode => node !== undefined)
    .map((node) => `${node.coordinateKey}:${node.id}`)
    .sort()[0] ?? '';
}

export function pinRefSortKey(pin: SchematicNetGraphPinRef): string {
  return `${pin.instanceId}:${pin.pinNumber ?? ''}:${pin.symbolPinId}`;
}

export function labelRefSortKey(label: SchematicNetGraphLabelRef): string {
  return `${label.scope}:${label.text}:${label.nodeId}`;
}

export function sheetPinRefSortKey(pin: SchematicNetGraphSheetPinRef): string {
  return `${pin.sheetId}:${pin.pinName}:${pin.nodeId}`;
}

export class UnionFind {
  private readonly parents: number[] = [];

  add(): void {
    this.parents.push(this.parents.length);
  }

  find(index: number): number {
    const parent = this.parents[index];
    if (parent === undefined) {
      throw new Error(`UnionFind index out of range: ${index}`);
    }
    if (parent !== index) {
      const root = this.find(parent);
      this.parents[index] = root;
      return root;
    }
    return parent;
  }

  union(left: number, right: number): void {
    const leftRoot = this.find(left);
    const rightRoot = this.find(right);
    if (leftRoot !== rightRoot) {
      this.parents[rightRoot] = leftRoot;
    }
  }
}
