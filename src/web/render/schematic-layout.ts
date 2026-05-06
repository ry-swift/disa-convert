import type {
  KicadAt,
  KicadPoint,
  SchematicBusEntryIR,
  SchematicBusIR,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicJunctionIR,
  SchematicLabelIR,
  SchematicNoConnectIR,
  SchematicSheetIR,
  SchematicWireIR,
  SymbolIR
} from '../../kicad/index.js';

export interface SchematicBounds {
  readonly minX: number;
  readonly minY: number;
  readonly maxX: number;
  readonly maxY: number;
}

export interface SchematicSymbolLayoutItem {
  readonly id: string;
  readonly instance: SchematicIR['symbols'][number];
  readonly symbol: SymbolIR | undefined;
}

export interface SchematicPolylineLayoutItem {
  readonly id: string;
  readonly points: readonly KicadPoint[];
  readonly item: SchematicWireIR | SchematicBusIR;
}

export interface SchematicNodeLayoutItem {
  readonly id: string;
  readonly at: KicadAt | undefined;
  readonly item: SchematicBusEntryIR | SchematicJunctionIR | SchematicNoConnectIR;
}

export interface SchematicLabelLayoutItem {
  readonly id: string;
  readonly at: KicadAt | undefined;
  readonly text: string;
  readonly item: SchematicLabelIR | SchematicGlobalLabelIR | SchematicHierarchicalLabelIR;
}

export interface SchematicSheetLayoutItem {
  readonly id: string;
  readonly at: KicadAt | undefined;
  readonly size: KicadPoint | undefined;
  readonly item: SchematicSheetIR;
}

export interface SchematicRenderLayout {
  readonly ir: SchematicIR;
  readonly symbols: readonly SchematicSymbolLayoutItem[];
  readonly wires: readonly SchematicPolylineLayoutItem[];
  readonly buses: readonly SchematicPolylineLayoutItem[];
  readonly busEntries: readonly SchematicNodeLayoutItem[];
  readonly junctions: readonly SchematicNodeLayoutItem[];
  readonly noConnects: readonly SchematicNodeLayoutItem[];
  readonly labels: readonly SchematicLabelLayoutItem[];
  readonly globalLabels: readonly SchematicLabelLayoutItem[];
  readonly hierarchicalLabels: readonly SchematicLabelLayoutItem[];
  readonly sheets: readonly SchematicSheetLayoutItem[];
  readonly sheetInstances: SchematicIR['sheetInstances'];
  readonly bounds: SchematicBounds;
}

export interface SchematicViewport {
  readonly minX: number;
  readonly minY: number;
  readonly width: number;
  readonly height: number;
  readonly scale: number;
  readonly offsetX: number;
  readonly offsetY: number;
}

export interface SchematicViewportOptions {
  readonly paddingMm?: number;
  readonly widthPx?: number;
  readonly heightPx?: number;
  readonly scale?: number;
  readonly offsetX?: number;
  readonly offsetY?: number;
}

const DEFAULT_BOUNDS: SchematicBounds = { minX: -10, minY: -10, maxX: 10, maxY: 10 };
const DEFAULT_PADDING_MM = 2.54;

// Schematic IR -> renderer-neutral layout:
// 这一层只收集 renderer 需要的稳定节点、库符号引用和 KiCad mm bounds，
// 不创建 SVG/PixiJS 对象，也不把屏幕坐标写回业务 IR。
export function createSchematicLayout(ir: SchematicIR): SchematicRenderLayout {
  const symbolByName = new Map(ir.libSymbols.map((symbol) => [symbol.name, symbol]));
  const symbols = ir.symbols.map((instance): SchematicSymbolLayoutItem => ({
    id: instance.id,
    instance,
    symbol: symbolByName.get(instance.libId)
  }));
  const wires = ir.wires.map((item): SchematicPolylineLayoutItem => ({ id: item.id, points: item.points, item }));
  const buses = ir.buses.map((item): SchematicPolylineLayoutItem => ({ id: item.id, points: item.points, item }));
  const busEntries = ir.busEntries.map((item): SchematicNodeLayoutItem => ({ id: item.id, at: item.at, item }));
  const junctions = ir.junctions.map((item): SchematicNodeLayoutItem => ({ id: item.id, at: item.at, item }));
  const noConnects = ir.noConnects.map((item): SchematicNodeLayoutItem => ({ id: item.id, at: item.at, item }));
  const labels = ir.labels.map((item): SchematicLabelLayoutItem => ({ id: item.id, at: item.at, text: item.text, item }));
  const globalLabels = ir.globalLabels.map((item): SchematicLabelLayoutItem => ({ id: item.id, at: item.at, text: item.text, item }));
  const hierarchicalLabels = ir.hierarchicalLabels.map((item): SchematicLabelLayoutItem => ({ id: item.id, at: item.at, text: item.text, item }));
  const sheets = ir.sheets.map((item): SchematicSheetLayoutItem => ({ id: item.id, at: item.at, size: item.size, item }));

  const partial = {
    symbols,
    wires,
    buses,
    busEntries,
    junctions,
    noConnects,
    labels,
    globalLabels,
    hierarchicalLabels,
    sheets
  };

  return {
    ir,
    ...partial,
    sheetInstances: ir.sheetInstances,
    bounds: createSchematicBounds(partial)
  };
}

export function createSchematicBounds(layoutInput: {
  readonly symbols?: readonly SchematicSymbolLayoutItem[];
  readonly wires?: readonly SchematicPolylineLayoutItem[];
  readonly buses?: readonly SchematicPolylineLayoutItem[];
  readonly busEntries?: readonly SchematicNodeLayoutItem[];
  readonly junctions?: readonly SchematicNodeLayoutItem[];
  readonly noConnects?: readonly SchematicNodeLayoutItem[];
  readonly labels?: readonly SchematicLabelLayoutItem[];
  readonly globalLabels?: readonly SchematicLabelLayoutItem[];
  readonly hierarchicalLabels?: readonly SchematicLabelLayoutItem[];
  readonly sheets?: readonly SchematicSheetLayoutItem[];
}): SchematicBounds {
  const points: KicadPoint[] = [];

  for (const item of layoutInput.symbols ?? []) {
    addPoint(points, item.instance.at);
  }
  for (const item of [...(layoutInput.wires ?? []), ...(layoutInput.buses ?? [])]) {
    for (const point of item.points) {
      addPoint(points, point);
    }
  }
  for (const item of [
    ...(layoutInput.busEntries ?? []),
    ...(layoutInput.junctions ?? []),
    ...(layoutInput.noConnects ?? [])
  ]) {
    addPoint(points, item.at);
    if ('size' in item.item && item.at && item.item.size) {
      addPoint(points, { x: item.at.x + item.item.size.x, y: item.at.y + item.item.size.y });
    }
  }
  for (const item of [
    ...(layoutInput.labels ?? []),
    ...(layoutInput.globalLabels ?? []),
    ...(layoutInput.hierarchicalLabels ?? [])
  ]) {
    addPoint(points, item.at);
  }
  for (const item of layoutInput.sheets ?? []) {
    addPoint(points, item.at);
    if (item.at && item.size) {
      addPoint(points, { x: item.at.x + item.size.x, y: item.at.y + item.size.y });
    }
    for (const pin of item.item.pins) {
      addPoint(points, pin.at);
    }
  }

  if (points.length === 0) {
    return DEFAULT_BOUNDS;
  }

  return {
    minX: Math.min(...points.map((point) => point.x)),
    minY: Math.min(...points.map((point) => point.y)),
    maxX: Math.max(...points.map((point) => point.x)),
    maxY: Math.max(...points.map((point) => point.y))
  };
}

export function createSchematicViewport(
  bounds: SchematicBounds,
  options: SchematicViewportOptions = {}
): SchematicViewport {
  const paddingMm = options.paddingMm ?? DEFAULT_PADDING_MM;
  const contentWidth = Math.max(bounds.maxX - bounds.minX, 1);
  const contentHeight = Math.max(bounds.maxY - bounds.minY, 1);
  const minX = bounds.minX - paddingMm;
  const minY = -bounds.maxY - paddingMm;
  const width = contentWidth + paddingMm * 2;
  const height = contentHeight + paddingMm * 2;
  const fitScale = options.widthPx && options.heightPx
    ? Math.min(options.widthPx / width, options.heightPx / height)
    : 1;

  return {
    minX,
    minY,
    width,
    height,
    scale: options.scale ?? fitScale,
    offsetX: options.offsetX ?? 0,
    offsetY: options.offsetY ?? 0
  };
}

export function schematicPointToSvgPoint(point: KicadPoint, _viewport?: SchematicViewport): KicadPoint {
  return {
    x: point.x,
    y: -point.y
  };
}

export function schematicPointToScreenPoint(point: KicadPoint, viewport: SchematicViewport): KicadPoint {
  const svgPoint = schematicPointToSvgPoint(point, viewport);
  return {
    x: (svgPoint.x - viewport.minX) * viewport.scale + viewport.offsetX,
    y: (svgPoint.y - viewport.minY) * viewport.scale + viewport.offsetY
  };
}

export function transformSchematicLocalPoint(point: KicadPoint, at: KicadAt | undefined): KicadPoint {
  if (!at) {
    return point;
  }
  const radians = (at.rotation * Math.PI) / 180;
  const cos = Math.cos(radians);
  const sin = Math.sin(radians);
  return {
    x: at.x + point.x * cos - point.y * sin,
    y: at.y + point.x * sin + point.y * cos
  };
}

function addPoint(points: KicadPoint[], point: KicadPoint | undefined): void {
  if (point && Number.isFinite(point.x) && Number.isFinite(point.y)) {
    points.push(point);
  }
}
