import type { SExprParseOptions } from '../sexpr/index.js';
import type { KicadDocumentKind } from './document.js';
import type { EditableSchematicElementRef } from './schematic-edit.js';
import type { SchematicIR } from './schematic-types.js';
import type { EditableSymbolElementRef, KicadPoint, SymbolLibraryIR } from './types.js';

export type KicadRuntimeExecutionTarget = 'browser' | 'browser-worker' | 'api-service' | 'background-worker';

export interface KicadRuntimeParseOptions extends SExprParseOptions {
  readonly fileName?: string;
  readonly executionTarget?: KicadRuntimeExecutionTarget;
  readonly maxSourceBytes?: number;
}

export interface KicadRuntimeMetricsBase {
  readonly kind: KicadDocumentKind;
  readonly sourceBytes: number;
  readonly sexprNodeCount: number;
}

export interface KicadSymbolLibraryRuntimeMetrics extends KicadRuntimeMetricsBase {
  readonly kind: 'symbol-library';
  readonly symbolDefinitionCount: number;
}

export interface KicadSchematicRuntimeMetrics extends KicadRuntimeMetricsBase {
  readonly kind: 'schematic';
  readonly symbolDefinitionCount: number;
  readonly schematicSymbolInstanceCount: number;
  readonly connectionNodeCount: number;
}

export type KicadRuntimeMetrics = KicadSymbolLibraryRuntimeMetrics | KicadSchematicRuntimeMetrics;

export interface KicadSymbolLibraryRuntimeDocument {
  readonly kind: 'symbol-library';
  readonly fileName?: string;
  readonly executionTarget?: KicadRuntimeExecutionTarget;
  readonly sourceBytes: number;
  readonly ir: SymbolLibraryIR;
  readonly metrics: KicadSymbolLibraryRuntimeMetrics;
}

export interface KicadSchematicRuntimeDocument {
  readonly kind: 'schematic';
  readonly fileName?: string;
  readonly executionTarget?: KicadRuntimeExecutionTarget;
  readonly sourceBytes: number;
  readonly ir: SchematicIR;
  readonly metrics: KicadSchematicRuntimeMetrics;
}

export type KicadRuntimeDocument = KicadSymbolLibraryRuntimeDocument | KicadSchematicRuntimeDocument;

export interface KicadImportResultDto {
  readonly designId: string;
  readonly revisionId: string;
  readonly sourceArtifactId: string;
  readonly kind: KicadDocumentKind;
  readonly ir: SymbolLibraryIR | SchematicIR;
  readonly metrics: KicadRuntimeMetrics;
}

export interface KicadExportRequestDto {
  readonly designId: string;
  readonly revisionId: string;
  readonly kind: KicadDocumentKind;
  readonly ir: SymbolLibraryIR | SchematicIR;
}

export interface KicadArtifactDto {
  readonly id: string;
  readonly kind: 'source' | 'export' | 'report' | 'golden-svg';
  readonly fileName: string;
  readonly contentType: string;
  readonly sizeBytes: number;
  readonly createdAt: string;
}

export type KicadJobStatus = 'queued' | 'running' | 'succeeded' | 'failed';

export interface KicadJobDto {
  readonly id: string;
  readonly designId: string;
  readonly status: KicadJobStatus;
  readonly kind: 'import' | 'export' | 'validation' | 'golden-svg';
  readonly createdAt: string;
  readonly updatedAt: string;
  readonly artifactIds?: readonly string[];
  readonly errorCode?: string;
  readonly errorMessage?: string;
}

export type KicadSemanticOperation =
  | {
      readonly kind: 'symbol.translate-element';
      readonly ref: EditableSymbolElementRef;
      readonly deltaMm: KicadPoint;
    }
  | {
      readonly kind: 'schematic.translate-element';
      readonly ref: EditableSchematicElementRef;
      readonly deltaMm: KicadPoint;
      readonly pointIndex?: number;
    }
  | {
      readonly kind: 'schematic.update-element';
      readonly ref: EditableSchematicElementRef;
      readonly patch: Record<string, unknown>;
    };

export interface KicadOperationEnvelopeDto {
  readonly id: string;
  readonly designId: string;
  readonly baseRevisionId: string;
  readonly createdAt: string;
  readonly operation: KicadSemanticOperation;
}
