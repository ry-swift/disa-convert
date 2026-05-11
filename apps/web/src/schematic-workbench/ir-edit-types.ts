import type { KicadAt, KicadPoint } from '@kicad-interop/sdk';

export type WebEditableSchematicElementKind =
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

export interface WebEditableSchematicElementRef {
  readonly kind: WebEditableSchematicElementKind;
  readonly id: string;
}

export interface WebEditableSchematicElementPatch {
  readonly value?: string;
  readonly at?: KicadAt;
  readonly points?: readonly KicadPoint[];
  readonly pointIndex?: number;
  readonly point?: KicadPoint;
}

export type WebSchematicEditCommand =
  | {
      readonly type: 'translate';
      readonly ref: WebEditableSchematicElementRef;
      readonly deltaMm: KicadPoint;
      readonly pointIndex?: number;
    }
  | {
      readonly type: 'update';
      readonly ref: WebEditableSchematicElementRef;
      readonly patch: WebEditableSchematicElementPatch;
    };

export interface WebSchematicEditDiagnostic {
  readonly severity: 'error';
  readonly code: 'target-not-found' | 'invalid-delta' | 'invalid-point' | 'point-index-out-of-range' | 'unsupported-patch';
  readonly message: string;
  readonly ref?: WebEditableSchematicElementRef;
}

export class WebSchematicEditError extends Error {
  readonly diagnostics: readonly WebSchematicEditDiagnostic[];

  constructor(message: string, diagnostics: readonly WebSchematicEditDiagnostic[]) {
    super(message);
    this.name = 'SchematicEditError';
    this.diagnostics = diagnostics;
  }
}
