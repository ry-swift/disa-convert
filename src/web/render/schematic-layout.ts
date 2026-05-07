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
  SymbolIR,
  SymbolUnitIR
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
  readonly units: readonly SymbolUnitIR[];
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

export interface SchematicPageLayout {
  readonly name: string;
  readonly width: number;
  readonly height: number;
}

export interface SchematicRenderLayout {
  readonly ir: SchematicIR;
  readonly page: SchematicPageLayout | undefined;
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
const PAPER_SIZES_MM: Record<string, SchematicPageLayout> = {
  A0: { name: 'A0', width: 1189, height: 841 },
  A1: { name: 'A1', width: 841, height: 594 },
  A2: { name: 'A2', width: 594, height: 420 },
  A3: { name: 'A3', width: 420, height: 297 },
  A4: { name: 'A4', width: 297, height: 210 },
  A5: { name: 'A5', width: 210, height: 148 },
  LETTER: { name: 'Letter', width: 279.4, height: 215.9 },
  LEGAL: { name: 'Legal', width: 355.6, height: 215.9 },
  LEDGER: { name: 'Ledger', width: 431.8, height: 279.4 }
};

// Schematic IR -> renderer-neutral layout:
// 这一层只收集 renderer 需要的稳定节点、库符号引用和 KiCad mm bounds，
// 不创建 SVG/PixiJS 对象，也不把屏幕坐标写回业务 IR。
export function createSchematicLayout(ir: SchematicIR): SchematicRenderLayout {
  const page = createSchematicPageLayout(ir.paper);
  const symbolByName = new Map(ir.libSymbols.map((symbol) => [symbol.name, symbol]));
  const symbols = ir.symbols.map((instance): SchematicSymbolLayoutItem => {
    const symbol = symbolByName.get(instance.libId);
    return {
      id: instance.id,
      instance,
      symbol,
      units: symbol ? selectSchematicSymbolUnits(symbol, instance) : []
    };
  });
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
    page,
    ...partial,
    sheetInstances: ir.sheetInstances,
    bounds: createSchematicBounds(partial, page)
  };
}

export function createSchematicPageLayout(paper: string | undefined): SchematicPageLayout | undefined {
  if (!paper) {
    return undefined;
  }
  return PAPER_SIZES_MM[paper.trim().toUpperCase()];
}

export function selectSchematicSymbolUnits(
  symbol: SymbolIR,
  instance: SchematicIR['symbols'][number]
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
}, page?: SchematicPageLayout | undefined): SchematicBounds {
  const points: KicadPoint[] = [];

  if (page) {
    addPoint(points, { x: 0, y: 0 });
    addPoint(points, { x: page.width, y: page.height });
  }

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
  const minY = bounds.minY - paddingMm;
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
    y: point.y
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
  // `.kicad_sch` 的页面坐标 Y 轴向下，而 embedded `.kicad_sym` 的局部符号坐标仍按
  // KiCad 符号坐标理解为 Y 轴向上。实例投影时先把局部 Y 转成页面方向，再按实例旋转放置。
  const radians = (at.rotation * Math.PI) / 180;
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

function addPoint(points: KicadPoint[], point: KicadPoint | undefined): void {
  if (point && Number.isFinite(point.x) && Number.isFinite(point.y)) {
    points.push(point);
  }
}
