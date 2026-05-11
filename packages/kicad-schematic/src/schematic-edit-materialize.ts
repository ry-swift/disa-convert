import type { SExprAtom, SExprList, SExprNode } from '@kicad-interop/sexpr';
import type { KicadPoint } from '@kicad-interop/core';
import { directChildLists, firstChildList } from '@kicad-interop/core';
import { toSchematicIR } from './schematic-ir.js';
import { parseKicadSchematicCst } from './schematic-parser.js';
import type {
  KicadSchematic,
  SchematicIR,
  SchematicSymbolInstanceIR
} from './schematic-types.js';
import {
  SchematicEditError,
  type SchematicLabelLikeIR,
  type SchematicPointNodeIR,
  type SchematicPolylineIR
} from './schematic-edit-types.js';
import {
  collectSchematicMaterializationDiagnostics,
  isBlockingSchematicDiagnostic
} from './schematic-edit-diagnostics.js';
import { formatCoordinate } from './schematic-edit-geometry.js';

export function materializeKicadSchematicFromIR(
  baseSchematic: KicadSchematic,
  editedIR: SchematicIR
): KicadSchematic {
  const diagnostics = collectSchematicMaterializationDiagnostics(baseSchematic, editedIR);
  const blocking = diagnostics.filter(isBlockingSchematicDiagnostic);
  if (blocking.length > 0) {
    throw new SchematicEditError('原理图编辑结果无法安全导出为 .kicad_sch。', blocking);
  }

  const source = cloneListWithoutSourceText(baseSchematic.source);
  const baseIR = toSchematicIR(baseSchematic);

  materializeSymbolInstanceSources(directChildLists(source, 'symbol'), baseIR.symbols, editedIR.symbols);
  materializePolylineSources(directChildLists(source, 'wire'), baseIR.wires, editedIR.wires);
  materializePolylineSources(directChildLists(source, 'bus'), baseIR.buses, editedIR.buses);
  materializePointNodeSources(directChildLists(source, 'bus_entry'), baseIR.busEntries, editedIR.busEntries);
  materializeLabelSources(directChildLists(source, 'label'), baseIR.labels, editedIR.labels);
  materializeLabelSources(directChildLists(source, 'global_label'), baseIR.globalLabels, editedIR.globalLabels);
  materializeLabelSources(directChildLists(source, 'hierarchical_label'), baseIR.hierarchicalLabels, editedIR.hierarchicalLabels);
  materializePointNodeSources(directChildLists(source, 'junction'), baseIR.junctions, editedIR.junctions);
  materializePointNodeSources(directChildLists(source, 'no_connect'), baseIR.noConnects, editedIR.noConnects);

  return parseKicadSchematicCst(source);
}

function materializeSymbolInstanceSources(
  sources: readonly SExprList[],
  baseItems: readonly SchematicSymbolInstanceIR[],
  editedItems: readonly SchematicSymbolInstanceIR[]
): void {
  baseItems.forEach((baseSymbol, index) => {
    const symbolSource = sources[index];
    const editedSymbol = editedItems.find((symbol) => symbol.id === baseSymbol.id);
    if (!symbolSource || !editedSymbol) {
      return;
    }

    materializeSymbolInstanceSource(symbolSource, baseSymbol, editedSymbol);
  });
}

function materializeSymbolInstanceSource(
  symbolSource: SExprList,
  baseSymbol: SchematicSymbolInstanceIR,
  editedSymbol: SchematicSymbolInstanceIR
): void {
  updatePointChild(symbolSource, 'at', editedSymbol.at);

  const propertySources = directChildLists(symbolSource, 'property');
  baseSymbol.properties.forEach((baseProperty, index) => {
    const propertySource = propertySources[index];
    const editedProperty = editedSymbol.properties.find((property) => property.id === baseProperty.id);
    if (propertySource && editedProperty) {
      writeStringAtom(propertySource, 2, editedProperty.value);
      updatePointChild(propertySource, 'at', editedProperty.at);
    }
  });
}

function materializePolylineSources<T extends SchematicPolylineIR>(
  sources: readonly SExprList[],
  baseItems: readonly T[],
  editedItems: readonly T[]
): void {
  baseItems.forEach((baseItem, index) => {
    const source = sources[index];
    const editedItem = editedItems.find((item) => item.id === baseItem.id);
    if (source && editedItem) {
      updatePtsChild(source, editedItem.points);
    }
  });
}

function materializeLabelSources<T extends SchematicLabelLikeIR>(
  sources: readonly SExprList[],
  baseItems: readonly T[],
  editedItems: readonly T[]
): void {
  baseItems.forEach((baseItem, index) => {
    const labelSource = sources[index];
    const editedItem = editedItems.find((item) => item.id === baseItem.id);
    if (labelSource && editedItem) {
      writeStringAtom(labelSource, 1, editedItem.text);
      updatePointChild(labelSource, 'at', editedItem.at);
    }
  });
}

function materializePointNodeSources<T extends SchematicPointNodeIR>(
  sources: readonly SExprList[],
  baseItems: readonly T[],
  editedItems: readonly T[]
): void {
  baseItems.forEach((baseItem, index) => {
    const source = sources[index];
    const editedItem = editedItems.find((item) => item.id === baseItem.id);
    if (source && editedItem) {
      updatePointChild(source, 'at', editedItem.at);
    }
  });
}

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

function updatePointChild(source: SExprList, head: string, point: KicadPoint | undefined): void {
  const pointList = firstChildList(source, head);
  if (!pointList || !point) {
    return;
  }
  updatePointList(pointList, point);
}

function updatePointList(list: SExprList, point: KicadPoint): void {
  writeNumberAtom(list, 1, point.x);
  writeNumberAtom(list, 2, point.y);
}

function writeNumberAtom(list: SExprList, index: number, value: number): void {
  list.items[index] = createNumberAtom(list, value, list.items[index]);
}

function writeStringAtom(list: SExprList, index: number, value: string): void {
  list.items[index] = createStringAtom(list, value, list.items[index]);
}

function createNumberAtom(list: SExprList, value: number, previous?: SExprNode): SExprAtom {
  const raw = formatCoordinate(value);
  return {
    kind: 'atom',
    atomType: 'number',
    value: raw,
    raw,
    span: previous?.span ?? list.span
  };
}

function createStringAtom(list: SExprList, value: string, previous?: SExprNode): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'string',
    value,
    raw: value,
    span: previous?.span ?? list.span
  };
}

function cloneListWithoutSourceText(list: SExprList): SExprList {
  return {
    kind: 'list',
    items: list.items.map(cloneNode),
    span: list.span
  };
}

function cloneNode(node: SExprNode): SExprNode {
  if (node.kind === 'atom') {
    return { ...node };
  }
  return cloneListWithoutSourceText(node);
}
