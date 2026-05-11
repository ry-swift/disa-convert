import { SExprParseError, type SourcePosition } from '@kicad-interop/sexpr';
import type {
  DisaSymbolPackageDiagnostic,
  DisaSymbolPackageWarning,
  SymbolLibraryIR
} from '@kicad-interop/symbol';
import type { SchematicIR } from '@kicad-interop/schematic';
import type {
  KicadSdkArtifactFormatId,
  KicadSdkDiagnostic,
  KicadSdkDiagnosticCode,
  KicadSdkDiagnosticSeverity,
  KicadSdkInputFormatId,
  KicadSdkMetrics,
  KicadSdkSourceFormatId
} from './sdk-types.js';

export function symbolMetrics(
  sourceBytes: number,
  library: SymbolLibraryIR,
  diagnostics: readonly KicadSdkDiagnostic[]
): KicadSdkMetrics {
  return {
    kind: 'symbol-library',
    sourceBytes,
    symbolDefinitionCount: library.symbols.length,
    diagnosticCount: diagnostics.length,
    blockingDiagnosticCount: blockingDiagnosticCount(diagnostics)
  };
}

export function schematicMetrics(
  sourceBytes: number,
  ir: SchematicIR,
  diagnostics: readonly KicadSdkDiagnostic[]
): KicadSdkMetrics {
  return {
    kind: 'schematic',
    sourceBytes,
    symbolDefinitionCount: ir.libSymbols.length,
    schematicSymbolInstanceCount: ir.symbols.length,
    connectionNodeCount: (
      ir.wires.length
      + ir.buses.length
      + ir.busEntries.length
      + ir.junctions.length
      + ir.noConnects.length
      + ir.labels.length
      + ir.globalLabels.length
      + ir.hierarchicalLabels.length
      + ir.sheets.length
    ),
    diagnosticCount: diagnostics.length,
    blockingDiagnosticCount: blockingDiagnosticCount(diagnostics)
  };
}

export function blockingDiagnosticCount(diagnostics: readonly KicadSdkDiagnostic[]): number {
  return diagnostics.filter((diagnostic) => diagnostic.severity === 'blocking').length;
}

export function diagnosticFromError(error: unknown, formatId: KicadSdkInputFormatId): KicadSdkDiagnostic {
  const message = error instanceof Error ? error.message : String(error);
  return createDiagnostic({
    severity: 'blocking',
    code: 'PARSE_ERROR',
    formatId: formatId === 'auto' ? undefined : formatId,
    message,
    position: error instanceof SExprParseError ? error.position : undefined
  });
}

export function disaDiagnosticToSdk(diagnostic: DisaSymbolPackageDiagnostic): KicadSdkDiagnostic {
  return createDiagnostic({
    severity: diagnostic.severity === 'blocking' ? 'blocking' : 'warning',
    code: `DISA_${diagnostic.code}`,
    formatId: 'disa-xml-dsym',
    message: diagnostic.message,
    path: diagnostic.path,
    details: diagnostic.elementId === undefined ? undefined : { elementId: diagnostic.elementId }
  });
}

export function disaWarningToSdk(warning: DisaSymbolPackageWarning): KicadSdkDiagnostic {
  return createDiagnostic({
    severity: 'warning',
    code: `DISA_${warning.code}`,
    message: warning.message,
    details: { elementId: warning.elementId }
  });
}

export function createDiagnostic(input: {
  readonly severity: KicadSdkDiagnosticSeverity;
  readonly code: KicadSdkDiagnosticCode | string;
  readonly message: string;
  readonly formatId?: KicadSdkSourceFormatId | KicadSdkArtifactFormatId | undefined;
  readonly path?: string | undefined;
  readonly position?: SourcePosition | undefined;
  readonly details?: Readonly<Record<string, unknown>> | undefined;
}): KicadSdkDiagnostic {
  return {
    severity: input.severity,
    code: input.code,
    message: input.message,
    ...(input.formatId === undefined ? {} : { formatId: input.formatId }),
    ...(input.path === undefined ? {} : { path: input.path }),
    ...(input.position === undefined ? {} : { position: input.position }),
    ...(input.details === undefined ? {} : { details: input.details })
  };
}

export function looksLikeXml(source: string): boolean {
  return source.trimStart().startsWith('<');
}

export function sanitizeSdkBaseName(input: string, extensionsToStrip: readonly string[], fallback: string): string {
  const lastPathSegment = input.trim().split(/[\\/]/).filter(Boolean).at(-1) ?? '';
  const lower = lastPathSegment.toLowerCase();
  const matchedExtension = extensionsToStrip.find((extension) => lower.endsWith(extension));
  const withoutExtension = matchedExtension ? lastPathSegment.slice(0, -matchedExtension.length) : lastPathSegment;
  const cleaned = withoutExtension
    .normalize('NFKC')
    .replace(/[<>:"|?*\u0000-\u001f]/g, '-')
    .replace(/\s+/g, '_')
    .replace(/_+/g, '_')
    .replace(/-+/g, '-')
    .replace(/^[._-]+|[._-]+$/g, '');

  return cleaned || fallback;
}

export function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}
