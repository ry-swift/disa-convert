import type {
  SchematicNetGraph,
  SchematicNetGraphDiagnostic,
  SchematicNetGraphNet,
  SchematicNetGraphNode
} from './schematic-netgraph-types.js';
import { uniqueNetLabelNames } from './schematic-netgraph-utils.js';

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

export function collectSemanticDiagnostics(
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
