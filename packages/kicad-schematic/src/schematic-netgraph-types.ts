import type { KicadPoint } from '@kicad-interop/core';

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

export interface BaseSchematicNetGraphNode {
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
