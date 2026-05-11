import type { KicadAt, KicadPoint } from '@kicad-interop/core';
import type {
  SchematicBusEntryIR,
  SchematicBusIR,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelIR,
  SchematicJunctionIR,
  SchematicLabelIR,
  SchematicNoConnectIR,
  SchematicWireIR
} from './schematic-types.js';

export type EditableSchematicElementKind =
  | 'symbol-instance'
  | 'property'
  | 'wire'
  | 'bus'
  | 'bus-entry'
  | 'label'
  | 'global-label'
  | 'hierarchical-label'
  | 'junction'
  | 'no-connect';

export interface EditableSchematicElementRef {
  readonly kind: EditableSchematicElementKind;
  readonly id: string;
}

export interface SchematicTranslateOptions {
  readonly pointIndex?: number;
}

export interface EditableSchematicElementPatch {
  readonly value?: string;
  readonly at?: KicadAt;
  readonly points?: readonly KicadPoint[];
  readonly pointIndex?: number;
  readonly point?: KicadPoint;
}

export type SchematicEditCommand =
  | {
      readonly type: 'translate';
      readonly ref: EditableSchematicElementRef;
      readonly deltaMm: KicadPoint;
      readonly pointIndex?: number;
    }
  | {
      readonly type: 'update';
      readonly ref: EditableSchematicElementRef;
      readonly patch: EditableSchematicElementPatch;
    };

export type SchematicEditDiagnosticCode =
  | 'unsupported-ref-kind'
  | 'unsupported-patch'
  | 'target-not-found'
  | 'invalid-delta'
  | 'invalid-point'
  | 'point-index-out-of-range'
  | 'missing-position'
  | 'materialization-structure-mismatch'
  | 'materialization-target-not-found';

export interface SchematicEditDiagnostic {
  readonly severity: 'error' | 'warning';
  readonly code: SchematicEditDiagnosticCode;
  readonly message: string;
  readonly ref?: EditableSchematicElementRef;
}

export class SchematicEditError extends Error {
  readonly diagnostics: readonly SchematicEditDiagnostic[];

  constructor(message: string, diagnostics: readonly SchematicEditDiagnostic[]) {
    super(message);
    this.name = 'SchematicEditError';
    this.diagnostics = diagnostics;
  }
}

export type SchematicPolylineIR = SchematicWireIR | SchematicBusIR;
export type SchematicLabelLikeIR = SchematicLabelIR | SchematicGlobalLabelIR | SchematicHierarchicalLabelIR;
export type SchematicPointNodeIR = SchematicBusEntryIR | SchematicJunctionIR | SchematicNoConnectIR;

export const SUPPORTED_REF_KINDS = new Set<EditableSchematicElementKind>([
  'symbol-instance',
  'property',
  'wire',
  'bus',
  'bus-entry',
  'label',
  'global-label',
  'hierarchical-label',
  'junction',
  'no-connect'
]);

export const POSITION_REF_KINDS = new Set<EditableSchematicElementKind>([
  'symbol-instance',
  'property',
  'bus-entry',
  'label',
  'global-label',
  'hierarchical-label',
  'junction',
  'no-connect'
]);
