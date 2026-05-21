import type { KicadDocumentKind } from '@kicad-interop/core';
import type {
  DisaSymbolPackageJson,
  KicadSymbolLibrary,
  SymbolLibraryIR
} from '@kicad-interop/symbol';
import type { KicadSchematic, SchematicIR } from '@kicad-interop/schematic';
import type { SourcePosition } from '@kicad-interop/sexpr';
import type { KicadRuntimeParseOptions } from './runtime-contracts.js';

export type KicadSdkInputFormatId =
  | 'auto'
  | 'kicad-symbol-lib'
  | 'gsch-symbol-lib'
  | 'kicad-schematic'
  | 'disa-json-dsym'
  | 'disa-xml-dsym';

export type KicadSdkSourceFormatId = Exclude<KicadSdkInputFormatId, 'auto'>;

export type KicadSdkArtifactFormatId =
  | 'kicad-symbol-lib'
  | 'gsch-symbol-lib'
  | 'kicad-schematic'
  | 'symbol-ir-json'
  | 'schematic-ir-json'
  | 'disa-json-dsym'
  | 'disa-xml-dsym';

export type KicadSdkConversionTarget = 'symbol-library-ir' | 'schematic-ir';

export type KicadSdkDiagnosticSeverity = 'info' | 'warning' | 'blocking';

export type KicadSdkDiagnosticCode =
  | 'UNSUPPORTED_FORMAT'
  | 'PARSE_ERROR'
  | 'UNSUPPORTED_CONVERSION'
  | 'UNSUPPORTED_EXPORT'
  | 'EMPTY_SYMBOL_LIBRARY'
  | 'DISA_DIAGNOSTIC';

export interface KicadSdkDiagnostic {
  readonly severity: KicadSdkDiagnosticSeverity;
  readonly code: KicadSdkDiagnosticCode | string;
  readonly message: string;
  readonly formatId?: KicadSdkSourceFormatId | KicadSdkArtifactFormatId;
  readonly path?: string;
  readonly position?: SourcePosition;
  readonly details?: Readonly<Record<string, unknown>>;
}

export interface KicadSdkMetrics {
  readonly kind: KicadDocumentKind;
  readonly sourceBytes: number;
  readonly symbolDefinitionCount: number;
  readonly schematicSymbolInstanceCount?: number;
  readonly connectionNodeCount?: number;
  readonly diagnosticCount: number;
  readonly blockingDiagnosticCount: number;
}

export interface KicadSdkInspectOptions extends KicadRuntimeParseOptions {
  readonly format?: KicadSdkInputFormatId;
}

export interface KicadSdkParseOptions extends KicadRuntimeParseOptions {
  readonly format?: KicadSdkInputFormatId;
}

export interface KicadSdkExportOptions {
  readonly formats?: readonly KicadSdkArtifactFormatId[];
  readonly filename?: string;
  readonly space?: number;
  readonly trailingNewline?: boolean;
  readonly disaBezierToleranceMm?: number;
}

export interface KicadSdkInspectResult {
  readonly ok: boolean;
  readonly formatId?: KicadSdkSourceFormatId;
  readonly kind?: KicadDocumentKind;
  readonly metrics?: KicadSdkMetrics;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
}

export interface KicadSdkSymbolLibraryDocument {
  readonly kind: 'symbol-library';
  readonly formatId: 'kicad-symbol-lib' | 'gsch-symbol-lib' | 'disa-json-dsym' | 'disa-xml-dsym';
  readonly ast?: KicadSymbolLibrary;
  readonly disaPackageJson?: DisaSymbolPackageJson;
  readonly ir: SymbolLibraryIR;
  readonly metrics: KicadSdkMetrics;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
}

export interface KicadSdkSchematicDocument {
  readonly kind: 'schematic';
  readonly formatId: 'kicad-schematic';
  readonly ast: KicadSchematic;
  readonly ir: SchematicIR;
  readonly metrics: KicadSdkMetrics;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
}

export type KicadSdkDocument = KicadSdkSymbolLibraryDocument | KicadSdkSchematicDocument;

export type KicadSdkParseResult =
  | {
      readonly ok: true;
      readonly document: KicadSdkDocument;
      readonly diagnostics: readonly KicadSdkDiagnostic[];
      readonly metrics: KicadSdkMetrics;
    }
  | {
      readonly ok: false;
      readonly diagnostics: readonly KicadSdkDiagnostic[];
      readonly metrics?: KicadSdkMetrics;
    };

export type KicadSdkConvertResult =
  | {
      readonly ok: true;
      readonly target: KicadSdkConversionTarget;
      readonly value: SymbolLibraryIR | SchematicIR;
      readonly diagnostics: readonly KicadSdkDiagnostic[];
    }
  | {
      readonly ok: false;
      readonly target: KicadSdkConversionTarget;
      readonly diagnostics: readonly KicadSdkDiagnostic[];
    };

export interface KicadSdkArtifact {
  readonly formatId: KicadSdkArtifactFormatId;
  readonly filename: string;
  readonly contentType: string;
  readonly content: string;
  readonly sizeBytes: number;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
}

export interface KicadSdkExportResult {
  readonly ok: boolean;
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
}
