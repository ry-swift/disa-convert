import type { KicadDocumentKind } from '@kicad-interop/core';
import {
  DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE,
  GSCH_SYMBOL_LIBRARY_CONTENT_TYPE,
  KICAD_SYMBOL_LIBRARY_CONTENT_TYPE,
  findUnsupportedGschSymbolLibraryUnknownEntries,
  parseGschSymbolLibrary,
  parseKicadSymbolLibrary,
  serializeDisaSymbolPackageJson,
  serializeDisaSymbolPackageXml,
  serializeGschSymbolLibraryFromIR,
  serializeKicadSymbolLibraryFromIR,
  serializeKicadSymbolLibrary,
  serializeSymbolLibraryJson,
  type DisaSymbolPackageWarning,
  type SymbolIR,
  type SymbolLibraryIR
} from '@kicad-interop/symbol';
import {
  parseKicadSchematic,
  serializeKicadSchematic,
  serializeSchematicJson
} from '@kicad-interop/schematic';
import {
  byteLength,
  createDiagnostic,
  disaWarningToSdk,
  sanitizeSdkBaseName
} from './sdk-diagnostics.js';
import type {
  KicadSdkArtifact,
  KicadSdkArtifactFormatId,
  KicadSdkDiagnostic,
  KicadSdkDocument,
  KicadSdkExportOptions,
  KicadSdkExportResult
} from './sdk-types.js';

const KICAD_SCHEMATIC_CONTENT_TYPE = 'application/x-kicad-schematic;charset=utf-8';
const JSON_CONTENT_TYPE = 'application/json;charset=utf-8';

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
  if (document.kind !== 'symbol-library') {
    return unsupportedExport('kicad-symbol-lib', document.kind, 'KiCad symbol export requires a symbol library document.');
  }

  const content = document.ast
    ? serializeKicadSymbolLibrary(document.ast, {
      trailingNewline: options.trailingNewline ?? true
    })
    : serializeKicadSymbolLibraryFromIR(document.ir, {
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
