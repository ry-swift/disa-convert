import { withOptional } from '@kicad-interop/core';
import type { KicadAt, KicadPoint } from '@kicad-interop/core';
import type { SchematicIR, SchematicSymbolInstanceIR } from './schematic-types.js';
import type { SymbolIR, SymbolUnitIR } from '@kicad-interop/symbol';

export type SchematicNetGraphNodeKind =
  | 'pin'
  | 'wire-endpoint'
  | 'bus-endpoint'
  | 'bus-entry'
  | 'junction'
  | 'label'
  | 'global-label'
  | 'hierarchical-label'
  | 'sheet-pin'
  | 'no-connect';

export type SchematicNetGraphDiagnosticCode =
  | 'missing-symbol-definition'
  | 'missing-pin-geometry'
  | 'floating-wire'
  | 'floating-label'
  | 'ambiguous-label'
  | 'no-connect-conflict'
  | 'unsupported-hierarchy';

export interface SchematicNetGraphPinRef {
  readonly instanceId: string;
  readonly instanceUuid?: string;
  readonly libId: string;
  readonly unit?: number;
  readonly bodyStyle?: number;
  readonly pinNumber?: string;
  readonly pinUuid?: string;
  readonly symbolPinId: string;
}

interface BaseSchematicNetGraphNode {
  readonly id: string;
  readonly kind: SchematicNetGraphNodeKind;
  readonly at: KicadPoint;
  readonly coordinateKey: string;
  readonly sourceId: string;
  readonly netId?: string;
}

export interface SchematicNetGraphPinNode extends BaseSchematicNetGraphNode {
  readonly kind: 'pin';
  readonly pin: SchematicNetGraphPinRef;
}

export interface SchematicNetGraphWireEndpointNode extends BaseSchematicNetGraphNode {
  readonly kind: 'wire-endpoint';
  readonly wireId: string;
  readonly pointIndex: number;
}

export interface SchematicNetGraphBusEndpointNode extends BaseSchematicNetGraphNode {
  readonly kind: 'bus-endpoint';
  readonly busId: string;
  readonly pointIndex: number;
}

export interface SchematicNetGraphBusEntryNode extends BaseSchematicNetGraphNode {
  readonly kind: 'bus-entry';
  readonly busEntryId: string;
}

export interface SchematicNetGraphJunctionNode extends BaseSchematicNetGraphNode {
  readonly kind: 'junction';
  readonly junctionId: string;
}

export interface SchematicNetGraphLabelNode extends BaseSchematicNetGraphNode {
  readonly kind: 'label' | 'global-label' | 'hierarchical-label';
  readonly text: string;
  readonly labelScope: 'local' | 'global' | 'hierarchical';
}

export interface SchematicNetGraphSheetPinNode extends BaseSchematicNetGraphNode {
  readonly kind: 'sheet-pin';
  readonly sheetId: string;
  readonly sheetUuid?: string;
  readonly pinName: string;
  readonly electricalType: string;
}

export interface SchematicNetGraphNoConnectNode extends BaseSchematicNetGraphNode {
  readonly kind: 'no-connect';
  readonly noConnectId: string;
}

export type SchematicNetGraphNode =
  | SchematicNetGraphPinNode
  | SchematicNetGraphWireEndpointNode
  | SchematicNetGraphBusEndpointNode
  | SchematicNetGraphBusEntryNode
  | SchematicNetGraphJunctionNode
  | SchematicNetGraphLabelNode
  | SchematicNetGraphSheetPinNode
  | SchematicNetGraphNoConnectNode;

export interface SchematicNetGraphLabelRef {
  readonly nodeId: string;
  readonly text: string;
  readonly scope: 'local' | 'global' | 'hierarchical';
}

export interface SchematicNetGraphSheetPinRef {
  readonly nodeId: string;
  readonly sheetId: string;
  readonly sheetUuid?: string;
  readonly pinName: string;
  readonly electricalType: string;
}

export interface SchematicNetGraphNet {
  readonly id: string;
  readonly name?: string;
  readonly nodeIds: readonly string[];
  readonly coordinateKeys: readonly string[];
  readonly pins: readonly SchematicNetGraphPinRef[];
  readonly labels: readonly SchematicNetGraphLabelRef[];
  readonly sheetPins: readonly SchematicNetGraphSheetPinRef[];
  readonly noConnectNodeIds: readonly string[];
}

export interface SchematicNetGraphDiagnostic {
  readonly severity: 'error' | 'warning';
  readonly code: SchematicNetGraphDiagnosticCode;
  readonly message: string;
  readonly sourceId?: string;
}

export interface SchematicNetGraph {
  readonly nodes: readonly SchematicNetGraphNode[];
  readonly nets: readonly SchematicNetGraphNet[];
  readonly diagnostics: readonly SchematicNetGraphDiagnostic[];
}

export interface SchematicNetGraphSnapshotNode {
  readonly id: string;
  readonly kind: SchematicNetGraphNodeKind;
  readonly at: KicadPoint;
  readonly coordinateKey: string;
  readonly sourceId: string;
  readonly netId?: string;
  readonly pin?: SchematicNetGraphPinRef;
  readonly text?: string;
  readonly sheetPin?: SchematicNetGraphSheetPinRef;
}

export interface SchematicNetGraphSnapshotNet {
  readonly id: string;
  readonly name?: string;
  readonly nodeIds: readonly string[];
  readonly coordinateKeys: readonly string[];
  readonly pins: readonly SchematicNetGraphPinRef[];
  readonly labels: readonly SchematicNetGraphLabelRef[];
  readonly sheetPins: readonly SchematicNetGraphSheetPinRef[];
  readonly noConnectNodeIds: readonly string[];
}

export interface SchematicNetGraphSnapshot {
  readonly nodes: readonly SchematicNetGraphSnapshotNode[];
  readonly nets: readonly SchematicNetGraphSnapshotNet[];
  readonly diagnostics: readonly SchematicNetGraphDiagnostic[];
}

export interface SchematicNetGraphSnapshotDiff {
  readonly changed: boolean;
  readonly beforeNetCount: number;
  readonly afterNetCount: number;
  readonly changedNetIds: readonly string[];
  readonly addedBlockingDiagnostics: readonly SchematicNetGraphDiagnostic[];
  readonly removedBlockingDiagnostics: readonly SchematicNetGraphDiagnostic[];
}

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

const COORDINATE_PRECISION = 4;
const POINT_ON_SEGMENT_EPSILON = 1e-4;

/**
 * 从 SchematicIR 推导原理图连接语义图。
 *
 * 当前覆盖 symbol pin、wire endpoint、junction、label、sheet pin
 * 与 no-connect marker，并生成导出前可消费的连接语义诊断。
 */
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

/**
 * 返回 NetGraph 诊断；该函数保持独立，便于后续加入编辑后导出门禁。
 */
export function collectSchematicNetGraphDiagnostics(
  graph: SchematicNetGraph
): readonly SchematicNetGraphDiagnostic[] {
  return graph.diagnostics;
}

/**
 * 判断 NetGraph 诊断是否阻断导出。
 */
export function isBlockingSchematicNetGraphDiagnostic(diagnostic: SchematicNetGraphDiagnostic): boolean {
  return diagnostic.severity === 'error';
}

/**
 * 生成稳定、可 JSON 序列化的 NetGraph 快照，供编辑后对比和外部验证基线使用。
 */
export function createSchematicNetGraphSnapshot(graph: SchematicNetGraph): SchematicNetGraphSnapshot {
  return {
    nodes: graph.nodes.map(snapshotNode).sort((left, right) => left.id.localeCompare(right.id)),
    nets: graph.nets.map(snapshotNet).sort((left, right) => left.id.localeCompare(right.id)),
    diagnostics: [...graph.diagnostics].sort(compareDiagnostics)
  };
}

/**
 * 对比两个稳定 NetGraph 快照，报告 net 拓扑和阻断诊断的变化。
 */
export function diffSchematicNetGraphSnapshots(
  before: SchematicNetGraphSnapshot,
  after: SchematicNetGraphSnapshot
): SchematicNetGraphSnapshotDiff {
  const beforeNetById = new Map(before.nets.map((net) => [net.id, stableStringify(net)]));
  const afterNetById = new Map(after.nets.map((net) => [net.id, stableStringify(net)]));
  const changedNetIds = [...new Set([...beforeNetById.keys(), ...afterNetById.keys()])]
    .filter((netId) => beforeNetById.get(netId) !== afterNetById.get(netId))
    .sort();
  const beforeBlocking = before.diagnostics.filter(isBlockingSchematicNetGraphDiagnostic);
  const afterBlocking = after.diagnostics.filter(isBlockingSchematicNetGraphDiagnostic);
  const beforeBlockingKeys = new Set(beforeBlocking.map(diagnosticKey));
  const afterBlockingKeys = new Set(afterBlocking.map(diagnosticKey));
  const addedBlockingDiagnostics = afterBlocking
    .filter((diagnostic) => !beforeBlockingKeys.has(diagnosticKey(diagnostic)))
    .sort(compareDiagnostics);
  const removedBlockingDiagnostics = beforeBlocking
    .filter((diagnostic) => !afterBlockingKeys.has(diagnosticKey(diagnostic)))
    .sort(compareDiagnostics);

  return {
    changed: before.nets.length !== after.nets.length
      || changedNetIds.length > 0
      || addedBlockingDiagnostics.length > 0
      || removedBlockingDiagnostics.length > 0,
    beforeNetCount: before.nets.length,
    afterNetCount: after.nets.length,
    changedNetIds,
    addedBlockingDiagnostics,
    removedBlockingDiagnostics
  };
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

function collectSemanticDiagnostics(
  nodes: readonly SchematicNetGraphNode[],
  nets: readonly SchematicNetGraphNet[]
): readonly SchematicNetGraphDiagnostic[] {
  const nodeById = new Map(nodes.map((node) => [node.id, node]));
  const diagnostics: SchematicNetGraphDiagnostic[] = [];

  for (const net of nets) {
    const netNodes = net.nodeIds
      .map((nodeId) => nodeById.get(nodeId))
      .filter((node): node is SchematicNetGraphNode => node !== undefined);
    const conductorEndpointCount = netNodes.filter((node) =>
      node.kind === 'wire-endpoint' || node.kind === 'bus-endpoint' || node.kind === 'bus-entry'
    ).length;
    const hasHierarchyPorts = net.labels.some((label) => label.scope === 'hierarchical') || net.sheetPins.length > 0;
    const uniqueLabelNames = uniqueNetLabelNames(net.labels);

    if (conductorEndpointCount > 0 && net.pins.length === 0 && net.labels.length === 0 && net.sheetPins.length === 0) {
      diagnostics.push({
        severity: 'warning',
        code: 'floating-wire',
        message: `NetGraph 检测到没有 pin 或 label 证据的悬空连线：${net.id}`,
        sourceId: net.id
      });
    }
    if (net.labels.length > 0 && conductorEndpointCount === 0 && net.pins.length === 0 && net.sheetPins.length === 0) {
      diagnostics.push({
        severity: 'warning',
        code: 'floating-label',
        message: `NetGraph 检测到未连接到 pin 或 wire 的 label：${net.id}`,
        sourceId: net.id
      });
    }
    if (uniqueLabelNames.length > 1) {
      diagnostics.push({
        severity: 'error',
        code: 'ambiguous-label',
        message: `同一连接分量上存在多个不同 label：${uniqueLabelNames.join(', ')}`,
        sourceId: net.id
      });
    }
    if (
      net.noConnectNodeIds.length > 0
      && (conductorEndpointCount > 0 || net.labels.length > 0 || net.sheetPins.length > 0 || net.pins.length > 1)
    ) {
      diagnostics.push({
        severity: 'error',
        code: 'no-connect-conflict',
        message: `no-connect marker 与已连接网络冲突：${net.id}`,
        sourceId: net.id
      });
    }
    if (hasHierarchyPorts) {
      diagnostics.push({
        severity: 'warning',
        code: 'unsupported-hierarchy',
        message: `当前 NetGraph 保留层级端口但不跨 sheet 展开：${net.id}`,
        sourceId: net.id
      });
    }
  }

  return diagnostics;
}

function deriveNetName(labels: readonly SchematicNetGraphLabelRef[]): string | undefined {
  const names = uniqueNetLabelNames(labels);
  return names.length === 1 ? names[0] : undefined;
}

function uniqueNetLabelNames(labels: readonly SchematicNetGraphLabelRef[]): readonly string[] {
  return [...new Set(labels.map((label) => label.text.trim()).filter(Boolean))].sort();
}

function selectNetGraphSymbolUnits(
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

function transformSchematicLocalPoint(point: KicadPoint, at: KicadAt | undefined): KicadPoint {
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

function pointIsOnSegment(point: KicadPoint, start: KicadPoint, end: KicadPoint): boolean {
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

function coordinateKey(point: KicadPoint): string {
  const normalized = normalizePoint(point);
  return `${normalized.x},${normalized.y}`;
}

function normalizePoint(point: KicadPoint): KicadPoint {
  return {
    x: roundCoordinate(point.x),
    y: roundCoordinate(point.y)
  };
}

function roundCoordinate(value: number): number {
  const rounded = Number(value.toFixed(COORDINATE_PRECISION));
  return Object.is(rounded, -0) ? 0 : rounded;
}

function groupSortKey(nodes: readonly SchematicNetGraphNode[], nodeIndexes: readonly number[]): string {
  return nodeIndexes
    .map((nodeIndex) => nodes[nodeIndex])
    .filter((node): node is SchematicNetGraphNode => node !== undefined)
    .map((node) => `${node.coordinateKey}:${node.id}`)
    .sort()[0] ?? '';
}

function pinRefSortKey(pin: SchematicNetGraphPinRef): string {
  return `${pin.instanceId}:${pin.pinNumber ?? ''}:${pin.symbolPinId}`;
}

function labelRefSortKey(label: SchematicNetGraphLabelRef): string {
  return `${label.scope}:${label.text}:${label.nodeId}`;
}

function sheetPinRefSortKey(pin: SchematicNetGraphSheetPinRef): string {
  return `${pin.sheetId}:${pin.pinName}:${pin.nodeId}`;
}

function snapshotNode(node: SchematicNetGraphNode): SchematicNetGraphSnapshotNode {
  const base = {
    id: node.id,
    kind: node.kind,
    at: node.at,
    coordinateKey: node.coordinateKey,
    sourceId: node.sourceId,
    netId: node.netId
  };
  if (node.kind === 'pin') {
    return withOptional({ ...base, pin: node.pin });
  }
  if (node.kind === 'label' || node.kind === 'global-label' || node.kind === 'hierarchical-label') {
    return withOptional({ ...base, text: node.text });
  }
  if (node.kind === 'sheet-pin') {
    const sheetPin = withOptional({
      nodeId: node.id,
      sheetId: node.sheetId,
      sheetUuid: node.sheetUuid,
      pinName: node.pinName,
      electricalType: node.electricalType
    });
    return withOptional({
      ...base,
      sheetPin
    });
  }
  return withOptional(base);
}

function snapshotNet(net: SchematicNetGraphNet): SchematicNetGraphSnapshotNet {
  return withOptional({
    id: net.id,
    name: net.name,
    nodeIds: [...net.nodeIds].sort(),
    coordinateKeys: [...net.coordinateKeys].sort(),
    pins: [...net.pins].sort((left, right) => pinRefSortKey(left).localeCompare(pinRefSortKey(right))),
    labels: [...net.labels].sort((left, right) => labelRefSortKey(left).localeCompare(labelRefSortKey(right))),
    sheetPins: [...net.sheetPins].sort((left, right) => sheetPinRefSortKey(left).localeCompare(sheetPinRefSortKey(right))),
    noConnectNodeIds: [...net.noConnectNodeIds].sort()
  });
}

function stableStringify(value: unknown): string {
  return JSON.stringify(value);
}

function compareDiagnostics(left: SchematicNetGraphDiagnostic, right: SchematicNetGraphDiagnostic): number {
  return diagnosticKey(left).localeCompare(diagnosticKey(right));
}

function diagnosticKey(diagnostic: SchematicNetGraphDiagnostic): string {
  return `${diagnostic.severity}:${diagnostic.code}:${diagnostic.sourceId ?? ''}:${diagnostic.message}`;
}

class UnionFind {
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
