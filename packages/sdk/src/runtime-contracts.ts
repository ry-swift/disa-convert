import type { SExprParseOptions } from '@kicad-interop/sexpr';
import type { KicadDocumentKind, KicadPoint } from '@kicad-interop/core';
import type { EditableSchematicElementRef, SchematicIR } from '@kicad-interop/schematic';
import type { EditableSymbolElementRef, SymbolLibraryIR } from '@kicad-interop/symbol';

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

export type KicadParseProviderId =
  | 'current-typescript'
  | 'cpp-native'
  | 'cpp-wasm'
  | 'kicadts-eval'
  | 'kiutils-oracle'
  | 'kicad-cli-oracle';

export type KicadApiDiagnosticSeverity = 'info' | 'warning' | 'blocking';

export type KicadApiDiagnosticCategory =
  | 'input'
  | 'parser'
  | 'serializer'
  | 'renderer'
  | 'kicad-compat'
  | 'environment';

export interface KicadApiDiagnostic {
  readonly severity: KicadApiDiagnosticSeverity;
  readonly code: string;
  readonly message: string;
  readonly category: KicadApiDiagnosticCategory;
  readonly details?: Readonly<Record<string, unknown>>;
}

export interface KicadParseProviderCapabilities {
  readonly parseSymbolLibrary: boolean;
  readonly parseSchematic: boolean;
  readonly serializeSymbolLibrary: boolean;
  readonly serializeSchematic: boolean;
  readonly preserveUnknownNodes: boolean;
  readonly sourcePreservingRoundTrip: boolean;
  readonly validationOracle: boolean;
  readonly productionDefault: boolean;
  readonly maturity: 'production' | 'experimental' | 'oracle' | 'partial';
}

export type KicadApiTargetFormat =
  | 'kicad-symbol-lib'
  | 'gsch-symbol-lib'
  | 'kicad-schematic'
  | 'symbol-ir-json'
  | 'schematic-ir-json';

export interface KicadImportRequestDto {
  readonly source: string;
  readonly fileName?: string;
  readonly providerId?: KicadParseProviderId;
  readonly maxSourceBytes?: number;
}

export type KicadImportResultDto =
  | {
      readonly ok: true;
      readonly parseProviderId: KicadParseProviderId;
      readonly sourceHash: string;
      readonly capabilities: KicadParseProviderCapabilities;
      readonly document: KicadRuntimeDocument;
      readonly metrics: KicadRuntimeMetrics;
      readonly diagnostics: readonly KicadApiDiagnostic[];
    }
  | {
      readonly ok: false;
      readonly parseProviderId: KicadParseProviderId;
      readonly sourceHash?: string;
      readonly capabilities: KicadParseProviderCapabilities;
      readonly diagnostics: readonly KicadApiDiagnostic[];
      readonly metrics?: KicadRuntimeMetrics;
    };

export interface KicadExampleDto {
  readonly id: string;
  readonly label: string;
  readonly kind: KicadDocumentKind;
  readonly fileName: string;
  readonly description?: string;
}

export interface KicadExamplesResultDto {
  readonly examples: readonly KicadExampleDto[];
}

export type KicadExampleImportResultDto = KicadImportResultDto & {
  readonly example: KicadExampleDto;
  readonly sourceText: string;
};

export interface KicadExportRequestDto {
  readonly kind: KicadDocumentKind;
  readonly ir: SymbolLibraryIR | SchematicIR;
  readonly targetFormat: KicadApiTargetFormat;
  readonly fileName?: string;
  readonly sourceText?: string;
  readonly preserveSourceText?: boolean;
  readonly providerId?: KicadParseProviderId;
}

export interface KicadArtifactDto {
  readonly id: string;
  readonly kind: 'source' | 'export' | 'report' | 'golden-svg';
  readonly fileName: string;
  readonly contentType: string;
  readonly sizeBytes: number;
  readonly createdAt: string;
  readonly content?: string;
}

export type KicadExportResultDto =
  | {
      readonly ok: true;
      readonly parseProviderId: KicadParseProviderId;
      readonly capabilities: KicadParseProviderCapabilities;
      readonly artifact: KicadArtifactDto;
      readonly diagnostics: readonly KicadApiDiagnostic[];
    }
  | {
      readonly ok: false;
      readonly parseProviderId: KicadParseProviderId;
      readonly capabilities: KicadParseProviderCapabilities;
      readonly diagnostics: readonly KicadApiDiagnostic[];
    };

export interface KicadValidateRequestDto {
  readonly source?: string;
  readonly kind?: KicadDocumentKind;
  readonly ir?: SymbolLibraryIR | SchematicIR;
  readonly fileName?: string;
  readonly providerId?: KicadParseProviderId;
  readonly checks?: readonly ('parse' | 'serialize' | 'kicad-cli')[];
}

export type KicadValidateResultDto =
  | {
      readonly ok: true;
      readonly parseProviderId: KicadParseProviderId;
      readonly sourceHash?: string;
      readonly capabilities: KicadParseProviderCapabilities;
      readonly diagnostics: readonly KicadApiDiagnostic[];
      readonly metrics?: KicadRuntimeMetrics;
    }
  | {
      readonly ok: false;
      readonly parseProviderId: KicadParseProviderId;
      readonly sourceHash?: string;
      readonly capabilities: KicadParseProviderCapabilities;
      readonly diagnostics: readonly KicadApiDiagnostic[];
      readonly metrics?: KicadRuntimeMetrics;
    };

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
