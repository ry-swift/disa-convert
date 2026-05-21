import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { basename, dirname, isAbsolute, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  diffSymbolLibrarySemantics,
  exportKicadSdkArtifacts,
  parseKicadSdkDocument
} from '@kicad-interop/sdk';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const defaultInput = '4xxx.kicad_sym';
const defaultReport = '.planning/validation/disa-symbol-roundtrip-report.json';
const disaFormats = ['disa-json-dsym', 'disa-xml-dsym'];
const targetFormats = ['kicad-symbol-lib', 'gsch-symbol-lib'];

if (import.meta.url === `file://${process.argv[1]}`) {
  const args = parseArgs(process.argv.slice(2));
  const report = createDisaSymbolRoundTripReport({
    input: args.input ?? defaultInput
  });
  const reportPath = resolveProjectPath(args.report ?? defaultReport);

  mkdirSync(dirname(reportPath), { recursive: true });
  writeFileSync(reportPath, `${JSON.stringify(stripUndefined(report), null, 2)}\n`, 'utf8');
  console.log(`DISA symbol round-trip report written: ${reportPath}`);

  if (!report.ok) {
    process.exitCode = 1;
  }
}

export function createDisaSymbolRoundTripReport(options = {}) {
  const sourcePath = resolveProjectPath(options.input ?? defaultInput);
  const source = readFileSync(sourcePath, 'utf8');
  const originalDocument = parseSymbolDocument(source, 'kicad-symbol-lib', basename(sourcePath));
  const originalCanonical = canonicalText(source, 'kicad-symbol-lib', basename(sourcePath));
  const disaExport = exportKicadSdkArtifacts(originalDocument, {
    formats: disaFormats,
    filename: basename(sourcePath),
    trailingNewline: true
  });
  const setupDiagnostics = [
    ...disaExport.diagnostics,
    ...(disaExport.ok ? [] : [blockingDiagnostic('DISA_EXPORT_FAILED', 'DISA export failed before round-trip validation.')])
  ];
  const routes = disaFormats.flatMap((disaFormat) => {
    const artifacts = disaExport.artifacts.filter((artifact) => artifact.formatId === disaFormat);
    const reparsed = reparseDisaArtifacts(originalDocument.ir, disaFormat, artifacts);
    return targetFormats.map((targetFormat) =>
      validateRoute({
        source,
        sourcePath,
        originalDocument,
        originalCanonical,
        disaFormat,
        targetFormat,
        reparsed,
        setupDiagnostics
      })
    );
  });

  return {
    source: projectRelativePath(sourcePath),
    sourceSizeBytes: Buffer.byteLength(source, 'utf8'),
    ok: routes.every((route) => route.ok),
    generatedAt: new Date().toISOString(),
    routes
  };
}

function validateRoute(input) {
  const routeDocument = symbolDocumentFromIR(input.disaFormat, input.reparsed.library, input.originalDocument);
  const targetExport = exportKicadSdkArtifacts(routeDocument, {
    formats: [input.targetFormat],
    filename: basename(input.sourcePath),
    trailingNewline: true
  });
  const artifact = targetExport.artifacts[0];
  const targetContent = artifact?.content ?? '';
  const targetParse = artifact
    ? parseKicadSdkDocument(targetContent, {
      format: input.targetFormat,
      fileName: artifact.filename
    })
    : { ok: false, diagnostics: [blockingDiagnostic('TARGET_ARTIFACT_MISSING', 'Target artifact was not generated.')] };
  const semanticDiff = diffSymbolLibrarySemantics(input.originalDocument.ir, input.reparsed.library);
  const byteEqual = input.targetFormat === 'kicad-symbol-lib' && input.source === targetContent;
  const targetCanonical = artifact ? canonicalText(targetContent, input.targetFormat, artifact.filename) : '';
  const canonicalEqual = input.originalCanonical === targetCanonical;
  const diagnostics = [
    ...input.setupDiagnostics,
    ...input.reparsed.diagnostics,
    ...targetExport.diagnostics,
    ...('diagnostics' in targetParse ? targetParse.diagnostics : []),
    ...byteEqual ? [] : [infoDiagnostic('BYTE_DIFF', 'DISA round-trip did not preserve byte-for-byte source text.')],
    ...canonicalEqual ? [] : [infoDiagnostic('CANONICAL_DIFF', 'DISA round-trip canonical text differs from source canonical text.')],
    ...semanticDiff.changes.length === 0 ? [] : [blockingDiagnostic(
      'SEMANTIC_DIFF',
      'DISA round-trip changed supported SymbolLibraryIR semantics.',
      { firstChange: semanticDiff.changes[0], changeCount: semanticDiff.changes.length }
    )]
  ];

  return {
    disaFormat: input.disaFormat,
    targetFormat: input.targetFormat,
    ok: diagnostics.every((diagnostic) => diagnostic.severity !== 'blocking'),
    byteEqual,
    canonicalEqual,
    semanticChangeCount: semanticDiff.changes.length,
    diagnostics,
    firstDifference: firstDifference({ byteEqual, canonicalEqual, semanticDiff })
  };
}

function reparseDisaArtifacts(originalLibrary, disaFormat, artifacts) {
  const diagnostics = [];
  const symbols = artifacts.flatMap((artifact) => {
    const parsed = parseKicadSdkDocument(artifact.content, {
      format: disaFormat,
      fileName: artifact.filename
    });
    diagnostics.push(...parsed.diagnostics);
    if (!parsed.ok || parsed.document.kind !== 'symbol-library') {
      return [];
    }
    return parsed.document.ir.symbols;
  });

  if (symbols.length !== originalLibrary.symbols.length) {
    diagnostics.push(blockingDiagnostic(
      'DISA_SYMBOL_COUNT_MISMATCH',
      `Expected ${originalLibrary.symbols.length} DISA symbols but reparsed ${symbols.length}.`
    ));
  }

  return {
    library: {
      ...originalLibrary,
      symbols
    },
    diagnostics
  };
}

function canonicalText(content, format, fileName) {
  const parsed = parseKicadSdkDocument(content, { format, fileName });
  if (!parsed.ok || parsed.document.kind !== 'symbol-library') {
    return '';
  }
  const exported = exportKicadSdkArtifacts(parsed.document, {
    formats: [format],
    filename: fileName,
    trailingNewline: true
  });
  return exported.artifacts[0]?.content ?? '';
}

function parseSymbolDocument(content, format, fileName) {
  const parsed = parseKicadSdkDocument(content, { format, fileName });
  if (!parsed.ok || parsed.document.kind !== 'symbol-library') {
    const messages = parsed.diagnostics.map((diagnostic) => diagnostic.message).join('; ');
    throw new Error(`Expected ${format} symbol library: ${messages}`);
  }
  return parsed.document;
}

function symbolDocumentFromIR(formatId, ir, sourceDocument) {
  return {
    kind: 'symbol-library',
    formatId,
    ir,
    metrics: {
      ...sourceDocument.metrics,
      sourceBytes: 0,
      symbolDefinitionCount: ir.symbols.length,
      diagnosticCount: 0,
      blockingDiagnosticCount: 0
    },
    diagnostics: []
  };
}

function firstDifference({ byteEqual, canonicalEqual, semanticDiff }) {
  if (!byteEqual) {
    return { gate: 'byte', path: '$' };
  }
  if (!canonicalEqual) {
    return { gate: 'canonical', path: '$' };
  }
  const firstSemanticChange = semanticDiff.changes[0];
  return firstSemanticChange ? { gate: 'semantic', path: firstSemanticChange.path } : undefined;
}

function infoDiagnostic(code, message, details) {
  return {
    severity: 'info',
    code,
    message,
    ...(details === undefined ? {} : { details })
  };
}

function blockingDiagnostic(code, message, details) {
  return {
    severity: 'blocking',
    code,
    message,
    ...(details === undefined ? {} : { details })
  };
}

function parseArgs(rawArgs) {
  const parsed = {
    input: undefined,
    report: undefined
  };

  for (let index = 0; index < rawArgs.length; index += 1) {
    const arg = rawArgs[index];
    switch (arg) {
      case '--':
        break;
      case '--input':
        parsed.input = requireNext(rawArgs, index, arg);
        index += 1;
        break;
      case '--report':
        parsed.report = requireNext(rawArgs, index, arg);
        index += 1;
        break;
      case '--help':
      case '-h':
        printHelp();
        process.exit(0);
        break;
      default:
        if (arg?.startsWith('--')) {
          throw new Error(`Unknown option: ${arg}`);
        }
    }
  }

  return parsed;
}

function requireNext(rawArgs, index, option) {
  const value = rawArgs[index + 1];
  if (!value || value.startsWith('--')) {
    throw new Error(`${option} requires a value`);
  }
  return value;
}

function resolveProjectPath(pathValue) {
  return isAbsolute(pathValue) ? pathValue : resolve(projectRoot, pathValue);
}

function projectRelativePath(pathValue) {
  return pathValue.startsWith(projectRoot) ? pathValue.slice(projectRoot.length + 1) : pathValue;
}

function stripUndefined(value) {
  if (Array.isArray(value)) {
    return value.map(stripUndefined);
  }
  if (!value || typeof value !== 'object') {
    return value;
  }
  return Object.fromEntries(
    Object.entries(value)
      .filter(([, entryValue]) => entryValue !== undefined)
      .map(([key, entryValue]) => [key, stripUndefined(entryValue)])
  );
}

function printHelp() {
  console.log(`Usage: pnpm run validate:disa-symbol-roundtrip -- [options]

Options:
  --input <path>   KiCad symbol library input. Default: ${defaultInput}
  --report <path>  JSON report path. Default: ${defaultReport}
`);
}
