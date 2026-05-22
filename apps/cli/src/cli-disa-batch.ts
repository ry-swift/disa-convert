import { readFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import {
  diffSymbolLibrarySemantics,
  exportKicadSdkArtifacts,
  parseKicadSdkDocument,
  type KicadSdkDiagnostic,
  type KicadSdkDocument,
  type KicadSdkExportResult,
  type KicadSdkInputFormatId,
  type KicadSdkMetrics,
  type SymbolIR,
  type SymbolLibraryIR
} from '@kicad-interop/sdk';
import {
  CliIoError,
  CliUsageError,
  KICAD_CLI_SCHEMA_VERSION,
  type CliInput,
  type CliInputFile,
  type KicadCliJsonResult,
  type ParsedCliOptions
} from './cli-runner-types.js';

type DisaBatchFormat = Extract<KicadSdkInputFormatId, 'disa-json-dsym' | 'disa-xml-dsym'>;
type SymbolLibraryDocument = Extract<KicadSdkDocument, { readonly kind: 'symbol-library' }>;

interface DisaBatchSuccess {
  readonly ok: true;
  readonly document: SymbolLibraryDocument;
  readonly exported: KicadSdkExportResult;
  readonly metrics: KicadSdkMetrics;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
}

interface DisaBatchFailure {
  readonly ok: false;
  readonly result: KicadCliJsonResult;
}

export type DisaBatchConvertResult = DisaBatchSuccess | DisaBatchFailure;

export function isDisaBatchInput(input: CliInput): input is CliInput & {
  readonly batchFormat: DisaBatchFormat;
  readonly directoryName: string;
  readonly files: readonly CliInputFile[];
} {
  return input.batchFormat !== undefined && input.directoryName !== undefined && input.files !== undefined;
}

export async function convertDisaBatchToKicadSymbolLibrary(
  options: ParsedCliOptions,
  input: CliInput & {
    readonly batchFormat: DisaBatchFormat;
    readonly directoryName: string;
    readonly files: readonly CliInputFile[];
  },
  cwd: string
): Promise<DisaBatchConvertResult> {
  validateDisaBatchConvertOptions(options);

  const compareDocument = options.compareSource === undefined
    ? undefined
    : await readCompareSource(options.compareSource, cwd, input.batchFormat);
  if (compareDocument && !compareDocument.ok) {
    return compareDocument;
  }

  const parsed = parseDisaBatchSymbols(input);
  if (!parsed.ok) {
    return {
      ok: false,
      result: failedConvertResult(input.batchFormat, parsed.diagnostics, parsed.metrics)
    };
  }

  const compareLibrary = compareDocument?.document.ir;
  const symbols = compareLibrary === undefined
    ? parsed.symbols
    : orderSymbolsLikeSource(parsed.symbols, compareLibrary);
  const library = createMergedLibrary(symbols, compareLibrary ?? parsed.metadata);
  const metrics = symbolMetrics(input.sourceBytes, library.symbols.length, parsed.diagnostics);
  const document: SymbolLibraryDocument = {
    kind: 'symbol-library',
    formatId: input.batchFormat,
    ir: library,
    metrics,
    diagnostics: parsed.diagnostics
  };
  const exported = exportKicadSdkArtifacts(document, {
    formats: ['kicad-symbol-lib'],
    filename: options.filename ?? input.directoryName,
    ...(options.space === undefined ? {} : { space: options.space }),
    trailingNewline: true
  });
  const diagnostics = [...parsed.diagnostics, ...exported.diagnostics];

  if (!exported.ok) {
    return {
      ok: false,
      result: failedConvertResult(input.batchFormat, diagnostics, metrics)
    };
  }

  if (compareDocument) {
    const compared = compareGeneratedArtifact(input.batchFormat, exported, compareDocument.document, metrics, diagnostics);
    if (!compared.ok) {
      return compared;
    }
  }

  return {
    ok: true,
    document,
    exported,
    metrics,
    diagnostics
  };
}

function validateDisaBatchConvertOptions(options: ParsedCliOptions): void {
  if (options.artifactFormats.length !== 1 || options.artifactFormats[0] !== 'kicad-symbol-lib') {
    throw new CliUsageError('DISA directory input only supports convert --format kicad-symbol-lib.');
  }
}

async function readCompareSource(
  compareSource: string,
  cwd: string,
  batchFormat: DisaBatchFormat
): Promise<{ readonly ok: true; readonly document: SymbolLibraryDocument } | DisaBatchFailure> {
  const sourcePath = resolve(cwd, compareSource);
  const source = await readBatchTextFile(sourcePath);
  const parsed = parseKicadSdkDocument(source, {
    format: 'kicad-symbol-lib',
    fileName: compareSource
  });
  if (!parsed.ok) {
    return {
      ok: false,
      result: failedConvertResult(batchFormat, parsed.diagnostics, parsed.metrics)
    };
  }
  if (parsed.document.kind !== 'symbol-library') {
    return {
      ok: false,
      result: failedConvertResult(batchFormat, [{
        severity: 'blocking',
        code: 'UNSUPPORTED_FORMAT',
        message: '--compare-source must point to a KiCad symbol library.'
      }], parsed.metrics)
    };
  }
  return { ok: true, document: parsed.document };
}

function parseDisaBatchSymbols(input: {
  readonly batchFormat: DisaBatchFormat;
  readonly sourceBytes: number;
  readonly files: readonly CliInputFile[];
}): {
  readonly ok: boolean;
  readonly symbols: readonly SymbolIR[];
  readonly metadata?: SymbolLibraryIR;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
  readonly metrics: KicadSdkMetrics;
} {
  const symbols: SymbolIR[] = [];
  const diagnostics: KicadSdkDiagnostic[] = [];
  let metadata: SymbolLibraryIR | undefined;

  for (const file of input.files) {
    const parsed = parseKicadSdkDocument(file.source, {
      format: input.batchFormat,
      fileName: file.fileName
    });
    diagnostics.push(...parsed.diagnostics);
    if (!parsed.ok) {
      continue;
    }
    if (parsed.document.kind !== 'symbol-library') {
      diagnostics.push({
        severity: 'blocking',
        code: 'UNSUPPORTED_FORMAT',
        formatId: input.batchFormat,
        message: `DISA batch file "${file.fileName}" did not parse as a symbol library.`
      });
      continue;
    }
    metadata ??= parsed.document.ir;
    symbols.push(...parsed.document.ir.symbols);
  }

  const metrics = symbolMetrics(input.sourceBytes, symbols.length, diagnostics);
  return {
    ok: diagnostics.every((diagnostic) => diagnostic.severity !== 'blocking'),
    symbols,
    ...(metadata === undefined ? {} : { metadata }),
    diagnostics,
    metrics
  };
}

function createMergedLibrary(symbols: readonly SymbolIR[], metadata: SymbolLibraryIR | undefined): SymbolLibraryIR {
  return {
    ...(metadata?.version === undefined ? {} : { version: metadata.version }),
    ...(metadata?.generator === undefined ? {} : { generator: metadata.generator }),
    ...(metadata?.generatorVersion === undefined ? {} : { generatorVersion: metadata.generatorVersion }),
    symbols
  };
}

function orderSymbolsLikeSource(symbols: readonly SymbolIR[], source: SymbolLibraryIR): readonly SymbolIR[] {
  const remaining = new Map<string, SymbolIR[]>();
  for (const symbol of symbols) {
    const bucket = remaining.get(symbol.name);
    if (bucket) {
      bucket.push(symbol);
    } else {
      remaining.set(symbol.name, [symbol]);
    }
  }

  const ordered: SymbolIR[] = [];
  for (const sourceSymbol of source.symbols) {
    const bucket = remaining.get(sourceSymbol.name);
    const next = bucket?.shift();
    if (next) {
      ordered.push(next);
    }
    if (bucket?.length === 0) {
      remaining.delete(sourceSymbol.name);
    }
  }
  ordered.push(...[...remaining.keys()].sort().flatMap((name) => remaining.get(name) ?? []));
  return ordered;
}

function compareGeneratedArtifact(
  batchFormat: DisaBatchFormat,
  exported: KicadSdkExportResult,
  compareDocument: SymbolLibraryDocument,
  metrics: KicadSdkMetrics,
  diagnostics: readonly KicadSdkDiagnostic[]
): DisaBatchFailure | { readonly ok: true } {
  const artifact = exported.artifacts[0];
  if (!artifact) {
    return {
      ok: false,
      result: failedConvertResult(batchFormat, [{
        severity: 'blocking',
        code: 'UNSUPPORTED_EXPORT',
        message: 'No KiCad symbol library artifact was generated.'
      }], metrics)
    };
  }

  const reparsed = parseKicadSdkDocument(artifact.content, {
    format: 'kicad-symbol-lib',
    fileName: artifact.filename
  });
  if (!reparsed.ok) {
    return {
      ok: false,
      result: failedConvertResult(batchFormat, [...diagnostics, ...reparsed.diagnostics], metrics)
    };
  }
  if (reparsed.document.kind !== 'symbol-library') {
    return {
      ok: false,
      result: failedConvertResult(batchFormat, [...diagnostics, {
        severity: 'blocking',
        code: 'UNSUPPORTED_FORMAT',
        formatId: 'kicad-symbol-lib',
        message: 'Generated KiCad symbol artifact did not parse as a symbol library.'
      }], metrics)
    };
  }

  const diff = diffSymbolLibrarySemantics(compareDocument.ir, reparsed.document.ir);
  const firstChange = diff.changes[0];
  if (firstChange) {
    return {
      ok: false,
      result: failedConvertResult(batchFormat, [...diagnostics, {
        severity: 'blocking',
        code: 'SEMANTIC_DIFF',
        formatId: 'kicad-symbol-lib',
        path: firstChange.path,
        message: `DISA batch rebuild changed symbol library semantics: ${diff.changes.length} difference(s), first at ${firstChange.path}.`,
        details: {
          changeCount: diff.changes.length,
          firstDifferencePath: firstChange.path,
          before: firstChange.before,
          after: firstChange.after
        }
      }], metrics)
    };
  }

  return { ok: true };
}

function failedConvertResult(
  formatId: DisaBatchFormat,
  diagnostics: readonly KicadSdkDiagnostic[],
  metrics?: KicadSdkMetrics
): KicadCliJsonResult {
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'convert',
    ok: false,
    exitCode: 1,
    formatId,
    kind: 'symbol-library',
    ...(metrics === undefined ? {} : { metrics }),
    diagnostics
  };
}

async function readBatchTextFile(path: string): Promise<string> {
  try {
    return await readFile(path, 'utf8');
  } catch (error) {
    throw new CliIoError(`Failed to read input file "${path}": ${errorMessage(error)}`);
  }
}

function symbolMetrics(
  sourceBytes: number,
  symbolDefinitionCount: number,
  diagnostics: readonly KicadSdkDiagnostic[]
): KicadSdkMetrics {
  return {
    kind: 'symbol-library',
    sourceBytes,
    symbolDefinitionCount,
    diagnosticCount: diagnostics.length,
    blockingDiagnosticCount: diagnostics.filter((diagnostic) => diagnostic.severity === 'blocking').length
  };
}

function errorMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}
