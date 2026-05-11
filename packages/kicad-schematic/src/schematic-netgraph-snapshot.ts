import { withOptional } from '@kicad-interop/core';
import type {
  SchematicNetGraph,
  SchematicNetGraphDiagnostic,
  SchematicNetGraphLabelNode,
  SchematicNetGraphNet,
  SchematicNetGraphNode,
  SchematicNetGraphPinNode,
  SchematicNetGraphSheetPinNode,
  SchematicNetGraphSheetPinRef,
  SchematicNetGraphSnapshot,
  SchematicNetGraphSnapshotDiff,
  SchematicNetGraphSnapshotNet,
  SchematicNetGraphSnapshotNode
} from './schematic-netgraph-types.js';
import { isBlockingSchematicNetGraphDiagnostic } from './schematic-netgraph-diagnostics.js';
import {
  labelRefSortKey,
  pinRefSortKey,
  sheetPinRefSortKey
} from './schematic-netgraph-utils.js';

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
