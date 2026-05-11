import { SExprParseError, type SourcePosition } from '@kicad-interop/sexpr';
import {
  GSCH_SYMBOL_LIBRARY_CONTENT_TYPE,
  KICAD_SYMBOL_LIBRARY_CONTENT_TYPE,
  findUnsupportedGschSymbolLibraryUnknownEntries,
  parseGschSymbolLibrary,
  parseKicadSymbolLibrary,
  serializeGschSymbolLibraryFromIR,
  serializeKicadSymbolLibrary,
  serializeSymbolLibraryJson,
  toSymbolLibraryIR,
  type KicadSymbolLibrary,
  type SymbolIR,
  type SymbolLibraryIR
} from '@kicad-interop/symbol';
import { parseKicadDocumentRoot, type KicadDocumentKind } from '@kicad-interop/core';
import {
  parseKicadSchematic,
  serializeKicadSchematic,
  serializeSchematicJson,
  toSchematicIR,
  type KicadSchematic,
  type SchematicIR
} from '@kicad-interop/schematic';
import {
  DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE,
  parseDisaSymbolPackageXml,
  serializeDisaSymbolPackageJson,
  serializeDisaSymbolPackageXml,
  toSymbolLibraryIRFromDisa,
  type DisaSymbolPackageDiagnostic,
  type DisaSymbolPackageJson,
  type DisaSymbolPackageWarning
} from '@kicad-interop/symbol';
import type { KicadRuntimeParseOptions } from './runtime-contracts.js';

export * from '@kicad-interop/core';
export * from '@kicad-interop/symbol';
export * from '@kicad-interop/schematic';
export * from './runtime.js';
export * from './runtime-contracts.js';

export type KicadSdkInputFormatId = 'auto' | 'kicad-symbol-lib' | 'gsch-symbol-lib' | 'kicad-schematic' | 'disa-xml-dsym';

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
  readonly formatId: 'kicad-symbol-lib' | 'gsch-symbol-lib' | 'disa-xml-dsym';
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

const KICAD_SCHEMATIC_CONTENT_TYPE = 'application/x-kicad-schematic;charset=utf-8';
const JSON_CONTENT_TYPE = 'application/json;charset=utf-8';

/**
 * 快速识别输入格式、文档种类和规模指标。
 *
 * 该入口不会触发下载、写文件或外部命令，适合 Web Worker、Node API 和 PC sidecar 在
 * 真正导入前做格式路由与资源限制判断。
 */
export function inspectKicadSdkSource(source: string, options: KicadSdkInspectOptions = {}): KicadSdkInspectResult {
  const result = parseKicadSdkDocument(source, options);
  if (!result.ok) {
    return {
      ok: false,
      diagnostics: result.diagnostics,
      ...(result.metrics === undefined ? {} : { metrics: result.metrics })
    };
  }

  return {
    ok: true,
    formatId: result.document.formatId,
    kind: result.document.kind,
    metrics: result.metrics,
    diagnostics: result.diagnostics
  };
}

/**
 * 执行跨端 SDK parse -> IR 流程，并以 discriminated union 返回结构化 diagnostics。
 */
export function parseKicadSdkDocument(source: string, options: KicadSdkParseOptions = {}): KicadSdkParseResult {
  const format = options.format ?? 'auto';
  if (format === 'disa-xml-dsym') {
    return parseDisaXmlSdkDocument(source);
  }

  if (format === 'kicad-symbol-lib') {
    return parseKicadSymbolSdkDocument(source, options);
  }

  if (format === 'gsch-symbol-lib') {
    return parseGschSymbolSdkDocument(source, options);
  }

  if (format === 'kicad-schematic') {
    return parseKicadSchematicSdkDocument(source, options);
  }

  try {
    const root = parseKicadDocumentRoot(source, options);
    if (root.kind === 'symbol-library') {
      return root.formatId === 'gsch-symbol-lib'
        ? parseGschSymbolSdkDocument(source, options)
        : parseKicadSymbolSdkDocument(source, options);
    }
    return parseKicadSchematicSdkDocument(source, options);
  } catch (error) {
    if (looksLikeXml(source)) {
      return parseDisaXmlSdkDocument(source);
    }
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, 'auto')]
    };
  }
}

/**
 * 将已解析 SDK 文档转换为调用方请求的 IR 类型。
 */
export function convertKicadSdkDocument(
  document: KicadSdkDocument,
  target: KicadSdkConversionTarget = document.kind === 'symbol-library' ? 'symbol-library-ir' : 'schematic-ir'
): KicadSdkConvertResult {
  if (target === 'symbol-library-ir' && document.kind === 'symbol-library') {
    return {
      ok: true,
      target,
      value: document.ir,
      diagnostics: []
    };
  }

  if (target === 'schematic-ir' && document.kind === 'schematic') {
    return {
      ok: true,
      target,
      value: document.ir,
      diagnostics: []
    };
  }

  return {
    ok: false,
    target,
    diagnostics: [createDiagnostic({
      severity: 'blocking',
      code: 'UNSUPPORTED_CONVERSION',
      message: `Document kind ${document.kind} cannot convert to ${target}.`
    })]
  };
}

/**
 * 从 SDK 文档导出文本 artifact；调用方负责保存、下载或通过 stdout 返回。
 */
export function exportKicadSdkArtifacts(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions = {}
): KicadSdkExportResult {
  const formats = options.formats ?? defaultExportFormats(document);
  const artifacts: KicadSdkArtifact[] = [];
  const diagnostics: KicadSdkDiagnostic[] = [];

  for (const format of formats) {
    const result = exportOneArtifact(document, format, options);
    artifacts.push(...result.artifacts);
    diagnostics.push(...result.diagnostics);
  }

  return {
    ok: diagnostics.every((diagnostic) => diagnostic.severity !== 'blocking'),
    artifacts,
    diagnostics
  };
}

function parseKicadSymbolSdkDocument(source: string, options: KicadSdkParseOptions): KicadSdkParseResult {
  try {
    const ast = parseKicadSymbolLibrary(source);
    const ir = toSymbolLibraryIR(ast);
    const diagnostics: readonly KicadSdkDiagnostic[] = [];
    const metrics = symbolMetrics(byteLength(source), ir, diagnostics);
    return {
      ok: true,
      document: {
        kind: 'symbol-library',
        formatId: 'kicad-symbol-lib',
        ast,
        ir,
        metrics,
        diagnostics
      },
      diagnostics,
      metrics
    };
  } catch (error) {
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, options.format ?? 'kicad-symbol-lib')]
    };
  }
}

function parseGschSymbolSdkDocument(source: string, options: KicadSdkParseOptions): KicadSdkParseResult {
  try {
    const ast = parseGschSymbolLibrary(source, options);
    const ir = toSymbolLibraryIR(ast);
    const diagnostics: readonly KicadSdkDiagnostic[] = [];
    const metrics = symbolMetrics(byteLength(source), ir, diagnostics);
    return {
      ok: true,
      document: {
        kind: 'symbol-library',
        formatId: 'gsch-symbol-lib',
        ast,
        ir,
        metrics,
        diagnostics
      },
      diagnostics,
      metrics
    };
  } catch (error) {
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, options.format ?? 'gsch-symbol-lib')]
    };
  }
}

function parseKicadSchematicSdkDocument(source: string, options: KicadSdkParseOptions): KicadSdkParseResult {
  try {
    const ast = parseKicadSchematic(source, options);
    const ir = toSchematicIR(ast);
    const diagnostics: readonly KicadSdkDiagnostic[] = [];
    const metrics = schematicMetrics(byteLength(source), ir, diagnostics);
    return {
      ok: true,
      document: {
        kind: 'schematic',
        formatId: 'kicad-schematic',
        ast,
        ir,
        metrics,
        diagnostics
      },
      diagnostics,
      metrics
    };
  } catch (error) {
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, options.format ?? 'kicad-schematic')]
    };
  }
}

function parseDisaXmlSdkDocument(source: string): KicadSdkParseResult {
  const parsed = parseDisaSymbolPackageXml(source);
  const imported = toSymbolLibraryIRFromDisa(parsed.packageJson);
  const diagnostics = [
    ...parsed.diagnostics.map(disaDiagnosticToSdk),
    ...imported.diagnostics.map(disaDiagnosticToSdk)
  ];
  const metrics = symbolMetrics(byteLength(source), imported.library, diagnostics);
  if (diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')) {
    return {
      ok: false,
      diagnostics,
      metrics
    };
  }

  return {
    ok: true,
    document: {
      kind: 'symbol-library',
      formatId: 'disa-xml-dsym',
      disaPackageJson: parsed.packageJson,
      ir: imported.library,
      metrics,
      diagnostics
    },
    diagnostics,
    metrics
  };
}

function exportOneArtifact(
  document: KicadSdkDocument,
  format: KicadSdkArtifactFormatId,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  switch (format) {
    case 'kicad-symbol-lib':
      return exportKicadSymbolArtifact(document, options);
    case 'gsch-symbol-lib':
      return exportGschSymbolArtifact(document, options);
    case 'kicad-schematic':
      return exportKicadSchematicArtifact(document, options);
    case 'symbol-ir-json':
      return exportSymbolJsonArtifact(document, options);
    case 'schematic-ir-json':
      return exportSchematicJsonArtifact(document, options);
    case 'disa-json-dsym':
      return exportDisaJsonArtifacts(document, options);
    case 'disa-xml-dsym':
      return exportDisaXmlArtifacts(document, options);
  }
}

function exportKicadSymbolArtifact(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (document.kind !== 'symbol-library' || !document.ast) {
    return unsupportedExport('kicad-symbol-lib', document.kind, 'KiCad symbol export requires a KiCad symbol AST source.');
  }

  const content = serializeKicadSymbolLibrary(document.ast, {
    trailingNewline: options.trailingNewline ?? true
  });
  parseKicadSymbolLibrary(content);
  return {
    artifacts: [createArtifact({
      formatId: 'kicad-symbol-lib',
      filename: `${symbolBaseName(document.ir, options.filename)}.kicad_sym`,
      contentType: KICAD_SYMBOL_LIBRARY_CONTENT_TYPE,
      content,
      diagnostics: []
    })],
    diagnostics: []
  };
}

function exportGschSymbolArtifact(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (document.kind !== 'symbol-library') {
    return unsupportedExport('gsch-symbol-lib', document.kind, 'GSch symbol export requires a symbol library document.');
  }
  const unsupportedUnknownEntries = document.ast
    ? findUnsupportedGschSymbolLibraryUnknownEntries(document.ast)
    : [];
  if (unsupportedUnknownEntries.length > 0) {
    return {
      artifacts: [],
      diagnostics: [createDiagnostic({
        severity: 'blocking',
        code: 'UNSUPPORTED_EXPORT',
        formatId: 'gsch-symbol-lib',
        message: 'GSch export would drop unsupported unknown symbol-library entries.',
        details: {
          unsupportedUnknownEntries: unsupportedUnknownEntries.slice(0, 20),
          totalUnsupportedUnknownEntryCount: unsupportedUnknownEntries.length
        }
      })]
    };
  }

  const content = serializeGschSymbolLibraryFromIR(document.ir, {
    trailingNewline: options.trailingNewline ?? true
  });
  parseGschSymbolLibrary(content);
  return {
    artifacts: [createArtifact({
      formatId: 'gsch-symbol-lib',
      filename: `${symbolBaseName(document.ir, options.filename, ['.gsch_symbol_lib', '.kicad_sym'])}.gsch_symbol_lib`,
      contentType: GSCH_SYMBOL_LIBRARY_CONTENT_TYPE,
      content,
      diagnostics: []
    })],
    diagnostics: []
  };
}

function exportKicadSchematicArtifact(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (document.kind !== 'schematic') {
    return unsupportedExport('kicad-schematic', document.kind, 'KiCad schematic export requires a schematic AST source.');
  }

  const content = serializeKicadSchematic(document.ast, {
    trailingNewline: options.trailingNewline ?? true
  });
  parseKicadSchematic(content);
  return {
    artifacts: [createArtifact({
      formatId: 'kicad-schematic',
      filename: `${sanitizeSdkBaseName(options.filename ?? 'schematic', ['.kicad_sch'], 'schematic')}.kicad_sch`,
      contentType: KICAD_SCHEMATIC_CONTENT_TYPE,
      content,
      diagnostics: []
    })],
    diagnostics: []
  };
}

function exportSymbolJsonArtifact(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (document.kind !== 'symbol-library') {
    return unsupportedExport('symbol-ir-json', document.kind, 'Symbol IR JSON export requires a symbol library document.');
  }

  const content = serializeSymbolLibraryJson(document.ir, jsonSerializeOptions(options));
  JSON.parse(content);
  return {
    artifacts: [createArtifact({
      formatId: 'symbol-ir-json',
      filename: `${symbolBaseName(document.ir, options.filename, ['.json', '.kicad_sym'])}.json`,
      contentType: JSON_CONTENT_TYPE,
      content,
      diagnostics: []
    })],
    diagnostics: []
  };
}

function exportSchematicJsonArtifact(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (document.kind !== 'schematic') {
    return unsupportedExport('schematic-ir-json', document.kind, 'Schematic IR JSON export requires a schematic document.');
  }

  const content = serializeSchematicJson(document.ir, jsonSerializeOptions(options));
  JSON.parse(content);
  return {
    artifacts: [createArtifact({
      formatId: 'schematic-ir-json',
      filename: `${sanitizeSdkBaseName(options.filename ?? 'schematic', ['.json', '.kicad_sch'], 'schematic')}.json`,
      contentType: JSON_CONTENT_TYPE,
      content,
      diagnostics: []
    })],
    diagnostics: []
  };
}

function exportDisaJsonArtifacts(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (document.kind !== 'symbol-library') {
    return unsupportedExport('disa-json-dsym', document.kind, 'DISA JSON export requires a symbol library document.');
  }
  return exportDisaArtifacts(document.ir, 'disa-json-dsym', options, (symbol, warnings) =>
    serializeDisaSymbolPackageJson(symbol, {
      ...disaSerializeOptions(options),
      onWarning: (warning) => warnings.push(warning)
    })
  );
}

function exportDisaXmlArtifacts(
  document: KicadSdkDocument,
  options: KicadSdkExportOptions
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (document.kind !== 'symbol-library') {
    return unsupportedExport('disa-xml-dsym', document.kind, 'DISA XML export requires a symbol library document.');
  }
  return exportDisaArtifacts(document.ir, 'disa-xml-dsym', options, (symbol, warnings) =>
    serializeDisaSymbolPackageXml(symbol, {
      ...disaSerializeOptions(options),
      onWarning: (warning) => warnings.push(warning)
    })
  );
}

function exportDisaArtifacts(
  library: SymbolLibraryIR,
  formatId: Extract<KicadSdkArtifactFormatId, 'disa-json-dsym' | 'disa-xml-dsym'>,
  options: KicadSdkExportOptions,
  serialize: (symbol: SymbolIR, warnings: DisaSymbolPackageWarning[]) => string
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  if (library.symbols.length === 0) {
    const diagnostic = createDiagnostic({
      severity: 'blocking',
      code: 'EMPTY_SYMBOL_LIBRARY',
      formatId,
      message: 'Symbol library is empty.'
    });
    return { artifacts: [], diagnostics: [diagnostic] };
  }

  const diagnostics: KicadSdkDiagnostic[] = [];
  const extension = formatId === 'disa-json-dsym' ? '.json.dsym' : '.xml.dsym';
  const contentType = formatId === 'disa-json-dsym'
    ? DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE
    : DISA_SYMBOL_PACKAGE_XML_MIME_TYPE;
  const useSharedFilename = library.symbols.length === 1 && options.filename !== undefined;

  return {
    artifacts: library.symbols.map((symbol) => {
      const warnings: DisaSymbolPackageWarning[] = [];
      const content = serialize(symbol, warnings);
      const artifactDiagnostics = warnings.map(disaWarningToSdk);
      diagnostics.push(...artifactDiagnostics);
      return createArtifact({
        formatId,
        filename: `${sanitizeSdkBaseName(
          useSharedFilename ? options.filename ?? symbol.name : symbol.name,
          [extension, '.json', '.xml', '.kicad_sym'],
          'symbol-package'
        )}${extension}`,
        contentType,
        content,
        diagnostics: artifactDiagnostics
      });
    }),
    diagnostics
  };
}

function defaultExportFormats(document: KicadSdkDocument): readonly KicadSdkArtifactFormatId[] {
  return document.kind === 'symbol-library' ? ['symbol-ir-json'] : ['schematic-ir-json'];
}

function jsonSerializeOptions(options: KicadSdkExportOptions): {
  readonly space?: number;
  readonly trailingNewline?: boolean;
} {
  return {
    ...(options.space === undefined ? {} : { space: options.space }),
    ...(options.trailingNewline === undefined ? {} : { trailingNewline: options.trailingNewline })
  };
}

function disaSerializeOptions(options: KicadSdkExportOptions): {
  readonly space?: number;
  readonly trailingNewline?: boolean;
  readonly bezierToleranceMm?: number;
} {
  return {
    ...jsonSerializeOptions(options),
    ...(options.disaBezierToleranceMm === undefined ? {} : { bezierToleranceMm: options.disaBezierToleranceMm })
  };
}

function unsupportedExport(
  formatId: KicadSdkArtifactFormatId,
  kind: KicadDocumentKind,
  message: string
): {
  readonly artifacts: readonly KicadSdkArtifact[];
  readonly diagnostics: readonly KicadSdkDiagnostic[];
} {
  return {
    artifacts: [],
    diagnostics: [createDiagnostic({
      severity: 'blocking',
      code: 'UNSUPPORTED_EXPORT',
      formatId,
      message,
      details: { kind }
    })]
  };
}

function createArtifact(input: Omit<KicadSdkArtifact, 'sizeBytes'>): KicadSdkArtifact {
  return {
    ...input,
    sizeBytes: byteLength(input.content)
  };
}

function symbolBaseName(
  library: SymbolLibraryIR,
  requestedFilename?: string,
  extensionsToStrip: readonly string[] = ['.kicad_sym']
): string {
  return sanitizeSdkBaseName(requestedFilename ?? library.symbols[0]?.name ?? 'symbol-library', extensionsToStrip, 'symbol-library');
}

function symbolMetrics(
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

function schematicMetrics(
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

function blockingDiagnosticCount(diagnostics: readonly KicadSdkDiagnostic[]): number {
  return diagnostics.filter((diagnostic) => diagnostic.severity === 'blocking').length;
}

function diagnosticFromError(error: unknown, formatId: KicadSdkInputFormatId): KicadSdkDiagnostic {
  const message = error instanceof Error ? error.message : String(error);
  return createDiagnostic({
    severity: 'blocking',
    code: 'PARSE_ERROR',
    formatId: formatId === 'auto' ? undefined : formatId,
    message,
    position: error instanceof SExprParseError ? error.position : undefined
  });
}

function disaDiagnosticToSdk(diagnostic: DisaSymbolPackageDiagnostic): KicadSdkDiagnostic {
  return createDiagnostic({
    severity: diagnostic.severity === 'blocking' ? 'blocking' : 'warning',
    code: `DISA_${diagnostic.code}`,
    formatId: 'disa-xml-dsym',
    message: diagnostic.message,
    path: diagnostic.path,
    details: diagnostic.elementId === undefined ? undefined : { elementId: diagnostic.elementId }
  });
}

function disaWarningToSdk(warning: DisaSymbolPackageWarning): KicadSdkDiagnostic {
  return createDiagnostic({
    severity: 'warning',
    code: `DISA_${warning.code}`,
    message: warning.message,
    details: { elementId: warning.elementId }
  });
}

function createDiagnostic(input: {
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

function looksLikeXml(source: string): boolean {
  return source.trimStart().startsWith('<');
}

function sanitizeSdkBaseName(input: string, extensionsToStrip: readonly string[], fallback: string): string {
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

function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}
