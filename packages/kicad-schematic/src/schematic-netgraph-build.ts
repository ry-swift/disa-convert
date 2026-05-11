import { withOptional } from '@kicad-interop/core';
import type { KicadAt, KicadPoint } from '@kicad-interop/core';
import type { SymbolIR } from '@kicad-interop/symbol';
import type { SchematicIR, SchematicSymbolInstanceIR } from './schematic-types.js';
import type {
  SchematicNetGraph,
  SchematicNetGraphDiagnostic,
  SchematicNetGraphLabelNode,
  SchematicNetGraphLabelRef,
  SchematicNetGraphNet,
  SchematicNetGraphNoConnectNode,
  SchematicNetGraphNode,
  SchematicNetGraphPinNode,
  SchematicNetGraphSheetPinNode,
  SchematicNetGraphSheetPinRef
} from './schematic-netgraph-types.js';
import { collectSemanticDiagnostics } from './schematic-netgraph-diagnostics.js';
import {
  UnionFind,
  coordinateKey,
  deriveNetName,
  groupSortKey,
  labelRefSortKey,
  normalizePoint,
  pinRefSortKey,
  pointIsOnSegment,
  selectNetGraphSymbolUnits,
  sheetPinRefSortKey,
  transformSchematicLocalPoint
} from './schematic-netgraph-utils.js';

interface SegmentRef {
  readonly startNodeIndex: number;
  readonly endNodeIndex: number;
  readonly start: KicadPoint;
  readonly end: KicadPoint;
}

interface MutableGraphBuildState {
  readonly nodes: SchematicNetGraphNode[];
  readonly diagnostics: SchematicNetGraphDiagnostic[];
  readonly nodeIndexesByCoordinate: Map<string, number[]>;
  readonly segments: SegmentRef[];
  readonly unionFind: UnionFind;
}

export function deriveSchematicNetGraph(ir: SchematicIR): SchematicNetGraph {
  const state: MutableGraphBuildState = {
    nodes: [],
    diagnostics: [],
    nodeIndexesByCoordinate: new Map(),
    segments: [],
    unionFind: new UnionFind()
  };
  const symbolByName = new Map(ir.libSymbols.map((symbol) => [symbol.name, symbol]));

  for (const symbolInstance of ir.symbols) {
    addSymbolPinNodes(state, symbolByName, symbolInstance);
  }
  for (const wire of ir.wires) {
    const wireNodeIndexes = wire.points
      .map((point, index) => addNode(state, {
        id: `${wire.id}/point:${index}`,
        kind: 'wire-endpoint',
        at: normalizePoint(point),
        coordinateKey: coordinateKey(point),
        sourceId: wire.id,
        wireId: wire.id,
        pointIndex: index
      }));

    for (let index = 1; index < wireNodeIndexes.length; index += 1) {
      const previousIndex = wireNodeIndexes[index - 1];
      const currentIndex = wireNodeIndexes[index];
      if (previousIndex === undefined || currentIndex === undefined) {
        continue;
      }
      state.unionFind.union(previousIndex, currentIndex);
      const start = state.nodes[previousIndex]?.at;
      const end = state.nodes[currentIndex]?.at;
      if (start && end) {
        state.segments.push({ startNodeIndex: previousIndex, endNodeIndex: currentIndex, start, end });
      }
    }
  }
  for (const bus of ir.buses) {
    const busNodeIndexes = bus.points
      .map((point, index) => addNode(state, {
        id: `${bus.id}/point:${index}`,
        kind: 'bus-endpoint',
        at: normalizePoint(point),
        coordinateKey: coordinateKey(point),
        sourceId: bus.id,
        busId: bus.id,
        pointIndex: index
      }));

    for (let index = 1; index < busNodeIndexes.length; index += 1) {
      const previousIndex = busNodeIndexes[index - 1];
      const currentIndex = busNodeIndexes[index];
      if (previousIndex === undefined || currentIndex === undefined) {
        continue;
      }
      state.unionFind.union(previousIndex, currentIndex);
      const start = state.nodes[previousIndex]?.at;
      const end = state.nodes[currentIndex]?.at;
      if (start && end) {
        state.segments.push({ startNodeIndex: previousIndex, endNodeIndex: currentIndex, start, end });
      }
    }
  }
  for (const busEntry of ir.busEntries) {
    if (!busEntry.at) {
      continue;
    }
    addNode(state, {
      id: busEntry.id,
      kind: 'bus-entry',
      at: normalizePoint(busEntry.at),
      coordinateKey: coordinateKey(busEntry.at),
      sourceId: busEntry.id,
      busEntryId: busEntry.id
    });
  }
  for (const junction of ir.junctions) {
    if (!junction.at) {
      continue;
    }
    addNode(state, {
      id: junction.id,
      kind: 'junction',
      at: normalizePoint(junction.at),
      coordinateKey: coordinateKey(junction.at),
      sourceId: junction.id,
      junctionId: junction.id
    });
  }
  for (const label of ir.labels) {
    addLabelNode(state, label.id, label.text, label.at, 'label', 'local');
  }
  for (const label of ir.globalLabels) {
    addLabelNode(state, label.id, label.text, label.at, 'global-label', 'global');
  }
  for (const label of ir.hierarchicalLabels) {
    addLabelNode(state, label.id, label.text, label.at, 'hierarchical-label', 'hierarchical');
  }
  for (const noConnect of ir.noConnects) {
    if (!noConnect.at) {
      continue;
    }
    addNode(state, {
      id: noConnect.id,
      kind: 'no-connect',
      at: normalizePoint(noConnect.at),
      coordinateKey: coordinateKey(noConnect.at),
      sourceId: noConnect.id,
      noConnectId: noConnect.id
    });
  }
  for (const sheet of ir.sheets) {
    for (const pin of sheet.pins) {
      if (!pin.at) {
        continue;
      }
      addNode(state, withOptional({
        id: pin.id,
        kind: 'sheet-pin' as const,
        at: normalizePoint(pin.at),
        coordinateKey: coordinateKey(pin.at),
        sourceId: pin.id,
        sheetId: sheet.id,
        sheetUuid: sheet.uuid,
        pinName: pin.name,
        electricalType: pin.electricalType
      }));
    }
  }

  unionCoincidentNodes(state);
  unionNodesOnWireSegments(state);

  return buildNetGraph(state);
}

function addSymbolPinNodes(
  state: MutableGraphBuildState,
  symbolByName: ReadonlyMap<string, SymbolIR>,
  symbolInstance: SchematicSymbolInstanceIR
): void {
  const symbol = symbolByName.get(symbolInstance.libId);
  if (!symbol) {
    state.diagnostics.push({
      severity: 'warning',
      code: 'missing-symbol-definition',
      message: `原理图符号实例缺少 embedded lib symbol 定义：${symbolInstance.libId}`,
      sourceId: symbolInstance.id
    });
    return;
  }

  for (const unit of selectNetGraphSymbolUnits(symbol, symbolInstance)) {
    for (const pin of unit.pins) {
      if (!pin.at) {
        state.diagnostics.push({
          severity: 'warning',
          code: 'missing-pin-geometry',
          message: `符号 pin 缺少 at 坐标，无法纳入 NetGraph：${pin.id}`,
          sourceId: symbolInstance.id
        });
        continue;
      }
      const at = normalizePoint(transformSchematicLocalPoint(pin.at, symbolInstance.at));
      const schematicPin = symbolInstance.pins.find((candidate) => candidate.number === pin.number);
      const pinRef = withOptional({
        instanceId: symbolInstance.id,
        instanceUuid: symbolInstance.uuid,
        libId: symbolInstance.libId,
        unit: symbolInstance.unit,
        bodyStyle: symbolInstance.bodyStyle,
        pinNumber: pin.number,
        pinUuid: schematicPin?.uuid,
        symbolPinId: pin.id
      });

      addNode(state, {
        id: `${symbolInstance.id}/${pin.id}`,
        kind: 'pin',
        at,
        coordinateKey: coordinateKey(at),
        sourceId: symbolInstance.id,
        pin: pinRef
      });
    }
  }
}

function addNode(state: MutableGraphBuildState, node: SchematicNetGraphNode): number {
  const nodeIndex = state.nodes.length;
  state.nodes.push(node);
  state.unionFind.add();
  const coordinateNodes = state.nodeIndexesByCoordinate.get(node.coordinateKey) ?? [];
  coordinateNodes.push(nodeIndex);
  state.nodeIndexesByCoordinate.set(node.coordinateKey, coordinateNodes);
  return nodeIndex;
}

function addLabelNode(
  state: MutableGraphBuildState,
  id: string,
  text: string,
  at: KicadAt | undefined,
  kind: 'label' | 'global-label' | 'hierarchical-label',
  labelScope: 'local' | 'global' | 'hierarchical'
): void {
  if (!at) {
    return;
  }
  addNode(state, {
    id,
    kind,
    at: normalizePoint(at),
    coordinateKey: coordinateKey(at),
    sourceId: id,
    text,
    labelScope
  });
}

function unionCoincidentNodes(state: MutableGraphBuildState): void {
  for (const nodeIndexes of state.nodeIndexesByCoordinate.values()) {
    const first = nodeIndexes[0];
    if (first === undefined) {
      continue;
    }
    for (const nodeIndex of nodeIndexes.slice(1)) {
      state.unionFind.union(first, nodeIndex);
    }
  }
}

function unionNodesOnWireSegments(state: MutableGraphBuildState): void {
  for (const segment of state.segments) {
    for (const [nodeIndex, node] of state.nodes.entries()) {
      if (!pointIsOnSegment(node.at, segment.start, segment.end)) {
        continue;
      }
      state.unionFind.union(segment.startNodeIndex, nodeIndex);
      state.unionFind.union(segment.endNodeIndex, nodeIndex);
    }
  }
}

function buildNetGraph(state: MutableGraphBuildState): SchematicNetGraph {
  const groups = new Map<number, number[]>();
  state.nodes.forEach((_node, index) => {
    const root = state.unionFind.find(index);
    const group = groups.get(root) ?? [];
    group.push(index);
    groups.set(root, group);
  });

  const sortedGroups = [...groups.values()].sort((left, right) =>
    groupSortKey(state.nodes, left).localeCompare(groupSortKey(state.nodes, right))
  );
  const netIdByRoot = new Map<number, string>();
  const nets: SchematicNetGraphNet[] = sortedGroups.map((nodeIndexes, index) => {
    const id = `net:${index + 1}`;
    for (const nodeIndex of nodeIndexes) {
      netIdByRoot.set(state.unionFind.find(nodeIndex), id);
    }
    const groupNodes = nodeIndexes
      .map((nodeIndex) => state.nodes[nodeIndex])
      .filter((node): node is SchematicNetGraphNode => node !== undefined)
      .sort((left, right) => left.id.localeCompare(right.id));
    const coordinateKeys = [...new Set(groupNodes.map((node) => node.coordinateKey))].sort();
    const pins = groupNodes
      .filter((node): node is SchematicNetGraphPinNode => node.kind === 'pin')
      .map((node) => node.pin)
      .sort((left, right) => pinRefSortKey(left).localeCompare(pinRefSortKey(right)));
    const labels = groupNodes
      .filter((node): node is SchematicNetGraphLabelNode =>
        node.kind === 'label' || node.kind === 'global-label' || node.kind === 'hierarchical-label'
      )
      .map((node): SchematicNetGraphLabelRef => ({
        nodeId: node.id,
        text: node.text,
        scope: node.labelScope
      }))
      .sort((left, right) => labelRefSortKey(left).localeCompare(labelRefSortKey(right)));
    const sheetPins = groupNodes
      .filter((node): node is SchematicNetGraphSheetPinNode => node.kind === 'sheet-pin')
      .map((node): SchematicNetGraphSheetPinRef => withOptional({
        nodeId: node.id,
        sheetId: node.sheetId,
        sheetUuid: node.sheetUuid,
        pinName: node.pinName,
        electricalType: node.electricalType
      }))
      .sort((left, right) => sheetPinRefSortKey(left).localeCompare(sheetPinRefSortKey(right)));
    const noConnectNodeIds = groupNodes
      .filter((node): node is SchematicNetGraphNoConnectNode => node.kind === 'no-connect')
      .map((node) => node.id)
      .sort();

    return withOptional({
      id,
      name: deriveNetName(labels),
      nodeIds: groupNodes.map((node) => node.id),
      coordinateKeys,
      pins,
      labels,
      sheetPins,
      noConnectNodeIds
    });
  });

  const nodes = state.nodes.map((node, index) => {
    const netId = netIdByRoot.get(state.unionFind.find(index));
    return withOptional({ ...node, netId });
  });

  return {
    nodes,
    nets,
    diagnostics: [...state.diagnostics, ...collectSemanticDiagnostics(nodes, nets)]
  };
}
