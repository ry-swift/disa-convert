import { createHash, randomUUID } from 'node:crypto';
import { TextEncoder } from 'node:util';
import { SExprParseError } from '@kicad-interop/sexpr';
import {
  collectDisaSymbolPackageDiagnostics,
  parseDisaSymbolPackageXml,
  toSymbolLibraryIRFromDisa,
  type DisaSymbolPackageDiagnostic,
  type DisaSymbolPackageJson,
  type DisaSymbolPackageParseResult
} from '@kicad-interop/symbol/disa';
import {
  GSCH_SYMBOL_LIBRARY_CONTENT_TYPE,
  KICAD_SYMBOL_LIBRARY_CONTENT_TYPE,
  materializeKicadSchematicFromIR,
  materializeKicadSymbolLibraryFromIR,
  parseGschSymbolLibrary,
  parseKicadRuntimeDocument,
  parseKicadSchematic,
  parseKicadSymbolLibrary,
  serializeGschSymbolLibraryFromIR,
  serializeKicadSchematic,
  serializeKicadSymbolLibrary,
  serializeSchematicJson,
  serializeSymbolLibraryJson,
  type KicadApiDiagnostic,
  type KicadApiDiagnosticCategory,
  type KicadApiTargetFormat,
  type KicadArtifactDto,
  type KicadExportRequestDto,
  type KicadExportResultDto,
  type KicadImportRequestDto,
  type KicadImportResultDto,
  type KicadParseProviderCapabilities,
  type KicadParseProviderId,
  type KicadRuntimeMetrics,
  type KicadRuntimeParseOptions,
  type KicadValidateRequestDto,
  type KicadValidateResultDto,
  type SchematicIR,
  type SymbolLibraryIR
} from '@kicad-interop/sdk';

export const KICAD_API_DEFAULT_MAX_SOURCE_BYTES = 10 * 1024 * 1024;
const JSON_CONTENT_TYPE = 'application/json;charset=utf-8';
const KICAD_SCHEMATIC_CONTENT_TYPE = 'application/x-kicad-schematic;charset=utf-8';

export interface ParserProvider {
  readonly id: KicadParseProviderId;
  readonly capabilities: KicadParseProviderCapabilities;
  parseSymbolLibrary(source: string, options?: KicadRuntimeParseOptions): KicadImportResultDto;
  parseSchematic(source: string, options?: KicadRuntimeParseOptions): KicadImportResultDto;
  parse(request: KicadImportRequestDto): KicadImportResultDto;
  serialize(request: KicadExportRequestDto): KicadExportResultDto;
  validate(request: KicadValidateRequestDto): KicadValidateResultDto;
}

const currentTypescriptCapabilities: KicadParseProviderCapabilities = {
  parseSymbolLibrary: true,
  parseSchematic: true,
  serializeSymbolLibrary: true,
  serializeSchematic: true,
  preserveUnknownNodes: true,
  sourcePreservingRoundTrip: true,
  validationOracle: false,
  productionDefault: true,
  maturity: 'production'
};

const partialCapabilities: KicadParseProviderCapabilities = {
  parseSymbolLibrary: false,
  parseSchematic: false,
  serializeSymbolLibrary: false,
  serializeSchematic: false,
  preserveUnknownNodes: false,
  sourcePreservingRoundTrip: false,
  validationOracle: false,
  productionDefault: false,
  maturity: 'partial'
};

const oracleCapabilities: KicadParseProviderCapabilities = {
  ...partialCapabilities,
  validationOracle: true,
  maturity: 'oracle'
};

export const parserProviderCatalog: Readonly<Record<KicadParseProviderId, KicadParseProviderCapabilities>> = {
  'current-typescript': currentTypescriptCapabilities,
  'kicadts-eval': {
    ...partialCapabilities,
    parseSchematic: true,
    maturity: 'experimental'
  },
  'kiutils-oracle': oracleCapabilities,
  'kicad-cli-oracle': oracleCapabilities
};

export function getParserProvider(providerId: KicadParseProviderId = 'current-typescript'): ParserProvider {
  if (providerId === 'current-typescript') {
    return currentTypescriptProvider;
  }
  return unsupportedProvider(providerId);
}

export function sourceHash(source: string): string {
  return createHash('sha256').update(source).digest('hex');
}

const currentTypescriptProvider: ParserProvider = {
  id: 'current-typescript',
  capabilities: currentTypescriptCapabilities,
  parseSymbolLibrary(source, options = {}) {
    return parseRuntimeImport({
      source,
      ...metadataOptions(options),
      providerId: 'current-typescript'
    }, 'symbol-library');
  },
  parseSchematic(source, options = {}) {
    return parseRuntimeImport({
      source,
      ...metadataOptions(options),
      providerId: 'current-typescript'
    }, 'schematic');
  },
  parse(request) {
    return parseRuntimeImport(request);
  },
  serialize(request) {
    return serializeRuntimeExport(request);
  },
  validate(request) {
    return validateRuntimeRequest(request);
  }
};

function unsupportedProvider(providerId: KicadParseProviderId): ParserProvider {
  const capabilities = parserProviderCatalog[providerId];
  const diagnostic = providerUnavailableDiagnostic(providerId);
  return {
    id: providerId,
    capabilities,
    parseSymbolLibrary: () => failedImport(providerId, capabilities, [diagnostic]),
    parseSchematic: () => failedImport(providerId, capabilities, [diagnostic]),
    parse: () => failedImport(providerId, capabilities, [diagnostic]),
    serialize: () => failedExport(providerId, capabilities, [diagnostic]),
    validate: () => failedValidate(providerId, capabilities, [diagnostic])
  };
}

function parseRuntimeImport(
  request: KicadImportRequestDto,
  expectedKind?: 'symbol-library' | 'schematic'
): KicadImportResultDto {
  const providerId = request.providerId ?? 'current-typescript';
  const capabilities = currentTypescriptCapabilities;
  try {
    if (looksLikeDisaSymbolPackage(request.source)) {
      if (expectedKind === 'schematic') {
        return failedImport(providerId, capabilities, [{
          severity: 'blocking',
          code: 'KICAD_KIND_MISMATCH',
          category: 'parser',
          message: 'Expected schematic, received symbol-library.',
          details: { expectedKind, actualKind: 'symbol-library' }
        }], sourceHash(request.source));
      }
      return parseDisaRuntimeImport(request);
    }

    const document = parseKicadRuntimeDocument(request.source, {
      ...(request.fileName === undefined ? {} : { fileName: request.fileName }),
      executionTarget: 'api-service',
      maxSourceBytes: request.maxSourceBytes ?? KICAD_API_DEFAULT_MAX_SOURCE_BYTES
    });
    if (expectedKind !== undefined && document.kind !== expectedKind) {
      return failedImport(providerId, capabilities, [{
        severity: 'blocking',
        code: 'KICAD_KIND_MISMATCH',
        category: 'parser',
        message: `Expected ${expectedKind}, received ${document.kind}.`,
        details: { expectedKind, actualKind: document.kind }
      }], sourceHash(request.source), document.metrics);
    }
    return {
      ok: true,
      parseProviderId: providerId,
      sourceHash: sourceHash(request.source),
      capabilities,
      document,
      metrics: document.metrics,
      diagnostics: []
    };
  } catch (error) {
    return failedImport(providerId, capabilities, [diagnosticFromError(error, 'parser')], safeSourceHash(request.source));
  }
}

function parseDisaRuntimeImport(request: KicadImportRequestDto): KicadImportResultDto {
  const providerId = request.providerId ?? 'current-typescript';
  const sourceBytes = byteLength(request.source);
  if (request.maxSourceBytes !== undefined && sourceBytes > request.maxSourceBytes) {
    throw Object.assign(new Error(`KiCad input exceeds ${request.maxSourceBytes} bytes`), {
      name: 'KicadRuntimeInputError'
    });
  }

  const parsed = parseDisaSymbolPackageContent(request.source);
  const imported = toSymbolLibraryIRFromDisa(parsed.packageJson);
  const diagnostics = [
    ...parsed.diagnostics.map(disaDiagnosticToApi),
    ...imported.diagnostics.map(disaDiagnosticToApi)
  ];
  const metrics: KicadRuntimeMetrics = {
    kind: 'symbol-library',
    sourceBytes,
    sexprNodeCount: 0,
    symbolDefinitionCount: imported.library.symbols.length
  };
  const hash = sourceHash(request.source);
  const blocking = diagnostics.filter((diagnostic) => diagnostic.severity === 'blocking');

  if (blocking.length > 0) {
    return failedImport(providerId, currentTypescriptCapabilities, diagnostics, hash, metrics);
  }

  return {
    ok: true,
    parseProviderId: providerId,
    sourceHash: hash,
    capabilities: currentTypescriptCapabilities,
    document: {
      kind: 'symbol-library',
      ...(request.fileName === undefined ? {} : { fileName: request.fileName }),
      executionTarget: 'api-service',
      sourceBytes,
      ir: imported.library,
      metrics
    },
    metrics,
    diagnostics
  };
}

function parseDisaSymbolPackageContent(source: string): DisaSymbolPackageParseResult {
  if (source.trimStart().startsWith('<')) {
    return parseDisaSymbolPackageXml(source);
  }

  try {
    const packageJson = JSON.parse(source) as DisaSymbolPackageJson;
    return {
      packageJson,
      diagnostics: collectDisaSymbolPackageDiagnostics(packageJson)
    };
  } catch (error) {
    return {
      packageJson: {},
      diagnostics: [{
        severity: 'blocking',
        code: 'INVALID_JSON',
        message: `DISA JSON DSYM 解析失败：${error instanceof Error ? error.message : String(error)}`
      }]
    };
  }
}

function looksLikeDisaSymbolPackage(source: string): boolean {
  const trimmed = source.trimStart();
  return trimmed.startsWith('<') || trimmed.startsWith('{');
}

function disaDiagnosticToApi(diagnostic: DisaSymbolPackageDiagnostic): KicadApiDiagnostic {
  return {
    severity: diagnostic.severity,
    code: `DISA_${diagnostic.code}`,
    category: 'parser',
    message: diagnostic.message,
    details: {
      ...(diagnostic.path === undefined ? {} : { path: diagnostic.path }),
      ...(diagnostic.elementId === undefined ? {} : { elementId: diagnostic.elementId })
    }
  };
}

function serializeRuntimeExport(request: KicadExportRequestDto): KicadExportResultDto {
  const providerId = request.providerId ?? 'current-typescript';
  const capabilities = currentTypescriptCapabilities;
  try {
    const artifact = createExportArtifact(request);
    return {
      ok: true,
      parseProviderId: providerId,
      capabilities,
      artifact,
      diagnostics: []
    };
  } catch (error) {
    return failedExport(providerId, capabilities, [diagnosticFromError(error, 'serializer')]);
  }
}

function validateRuntimeRequest(request: KicadValidateRequestDto): KicadValidateResultDto {
  const providerId = request.providerId ?? 'current-typescript';
  const capabilities = currentTypescriptCapabilities;
  const checks = request.checks ?? ['parse'];
  const diagnostics: KicadApiDiagnostic[] = [];
  let metrics: KicadRuntimeMetrics | undefined;
  let hash: string | undefined;

  if (request.source !== undefined && checks.includes('parse')) {
    const parsed = parseRuntimeImport({
      source: request.source,
      ...(request.fileName === undefined ? {} : { fileName: request.fileName }),
      providerId
    });
    hash = parsed.sourceHash;
    diagnostics.push(...parsed.diagnostics);
    metrics = parsed.metrics;
  }

  if (checks.includes('serialize') && request.ir !== undefined && request.kind !== undefined) {
    const targetFormat = request.kind === 'symbol-library' ? 'symbol-ir-json' : 'schematic-ir-json';
    const exported = serializeRuntimeExport({
      kind: request.kind,
      ir: request.ir,
      targetFormat,
      ...(request.fileName === undefined ? {} : { fileName: request.fileName }),
      providerId
    });
    diagnostics.push(...exported.diagnostics);
  }

  if (checks.includes('kicad-cli')) {
    diagnostics.push({
      severity: 'warning',
      code: 'KICAD_CLI_ORACLE_NOT_CONFIGURED',
      category: 'environment',
      message: 'KiCad CLI oracle is not configured for the stateless API service.'
    });
  }

  const ok = diagnostics.every((diagnostic) => diagnostic.severity !== 'blocking');
  return {
    ok,
    parseProviderId: providerId,
    capabilities,
    diagnostics,
    ...(hash === undefined ? {} : { sourceHash: hash }),
    ...(metrics === undefined ? {} : { metrics })
  };
}

function createExportArtifact(request: KicadExportRequestDto): KicadArtifactDto {
  switch (request.targetFormat) {
    case 'symbol-ir-json':
      assertKind(request.kind, 'symbol-library', request.targetFormat);
      return artifactFromContent(request.targetFormat, jsonFilename(request.fileName, 'symbol-library'), JSON_CONTENT_TYPE, serializeSymbolLibraryJson(request.ir as SymbolLibraryIR));
    case 'schematic-ir-json':
      assertKind(request.kind, 'schematic', request.targetFormat);
      return artifactFromContent(request.targetFormat, jsonFilename(request.fileName, 'schematic'), JSON_CONTENT_TYPE, serializeSchematicJson(request.ir as SchematicIR));
    case 'gsch-symbol-lib':
      assertKind(request.kind, 'symbol-library', request.targetFormat);
      return gschArtifact(request.ir as SymbolLibraryIR, request.fileName);
    case 'kicad-symbol-lib':
      assertKind(request.kind, 'symbol-library', request.targetFormat);
      return kicadSymbolArtifact(request);
    case 'kicad-schematic':
      assertKind(request.kind, 'schematic', request.targetFormat);
      return kicadSchematicArtifact(request);
  }
}

function gschArtifact(ir: SymbolLibraryIR, fileName?: string): KicadArtifactDto {
  const content = serializeGschSymbolLibraryFromIR(ir, { trailingNewline: true });
  parseGschSymbolLibrary(content);
  return artifactFromContent('gsch-symbol-lib', `${baseName(fileName ?? ir.symbols[0]?.name ?? 'symbol-library', ['.gsch_symbol_lib', '.kicad_sym'])}.gsch_symbol_lib`, GSCH_SYMBOL_LIBRARY_CONTENT_TYPE, content);
}

function kicadSymbolArtifact(request: KicadExportRequestDto): KicadArtifactDto {
  if (request.sourceText === undefined) {
    throw unsupportedNativeExport('kicad-symbol-lib');
  }
  const baseLibrary = parseKicadSymbolLibrary(request.sourceText);
  const materialized = materializeKicadSymbolLibraryFromIR(baseLibrary, request.ir as SymbolLibraryIR);
  const content = serializeKicadSymbolLibrary(materialized, {
    trailingNewline: true,
    ...(request.preserveSourceText === undefined ? {} : { preserveSourceText: request.preserveSourceText })
  });
  parseKicadSymbolLibrary(content);
  return artifactFromContent('kicad-symbol-lib', `${baseName(request.fileName ?? materialized.symbols[0]?.name ?? 'symbol-library', ['.kicad_sym'])}.kicad_sym`, KICAD_SYMBOL_LIBRARY_CONTENT_TYPE, content);
}

function kicadSchematicArtifact(request: KicadExportRequestDto): KicadArtifactDto {
  if (request.sourceText === undefined) {
    throw unsupportedNativeExport('kicad-schematic');
  }
  const baseSchematic = parseKicadSchematic(request.sourceText);
  const materialized = materializeKicadSchematicFromIR(baseSchematic, request.ir as SchematicIR);
  const content = serializeKicadSchematic(materialized, {
    trailingNewline: true,
    ...(request.preserveSourceText === undefined ? {} : { preserveSourceText: request.preserveSourceText })
  });
  parseKicadSchematic(content);
  return artifactFromContent('kicad-schematic', `${baseName(request.fileName ?? 'schematic', ['.kicad_sch'])}.kicad_sch`, KICAD_SCHEMATIC_CONTENT_TYPE, content);
}

function artifactFromContent(
  targetFormat: KicadApiTargetFormat,
  fileName: string,
  contentType: string,
  content: string
): KicadArtifactDto {
  return {
    id: `${targetFormat}-${randomUUID()}`,
    kind: 'export',
    fileName,
    contentType,
    sizeBytes: byteLength(content),
    createdAt: new Date().toISOString(),
    content
  };
}

function assertKind(actual: string, expected: string, targetFormat: KicadApiTargetFormat): void {
  if (actual !== expected) {
    const error = new Error(`${targetFormat} export requires ${expected}, received ${actual}.`);
    error.name = 'KicadApiUnsupportedExportError';
    throw error;
  }
}

function unsupportedNativeExport(targetFormat: KicadApiTargetFormat): Error {
  const error = new Error(`${targetFormat} export requires sourceText so unknown KiCad nodes can be preserved.`);
  error.name = 'KicadApiUnsupportedExportError';
  return error;
}

function failedImport(
  providerId: KicadParseProviderId,
  capabilities: KicadParseProviderCapabilities,
  diagnostics: readonly KicadApiDiagnostic[],
  hash?: string,
  metrics?: KicadRuntimeMetrics
): KicadImportResultDto {
  return {
    ok: false,
    parseProviderId: providerId,
    capabilities,
    diagnostics,
    ...(hash === undefined ? {} : { sourceHash: hash }),
    ...(metrics === undefined ? {} : { metrics })
  };
}

function failedExport(
  providerId: KicadParseProviderId,
  capabilities: KicadParseProviderCapabilities,
  diagnostics: readonly KicadApiDiagnostic[]
): KicadExportResultDto {
  return {
    ok: false,
    parseProviderId: providerId,
    capabilities,
    diagnostics
  };
}

function failedValidate(
  providerId: KicadParseProviderId,
  capabilities: KicadParseProviderCapabilities,
  diagnostics: readonly KicadApiDiagnostic[]
): KicadValidateResultDto {
  return {
    ok: false,
    parseProviderId: providerId,
    capabilities,
    diagnostics
  };
}

function diagnosticFromError(error: unknown, fallbackCategory: KicadApiDiagnosticCategory): KicadApiDiagnostic {
  if (error instanceof Error && error.name === 'KicadRuntimeInputError') {
    return {
      severity: 'blocking',
      code: 'KICAD_INPUT_TOO_LARGE',
      category: 'input',
      message: error.message
    };
  }
  if (error instanceof Error && error.name === 'KicadApiUnsupportedExportError') {
    return {
      severity: 'blocking',
      code: 'KICAD_UNSUPPORTED_EXPORT',
      category: 'serializer',
      message: error.message
    };
  }
  const details = error instanceof SExprParseError
    ? { position: error.position }
    : undefined;
  return {
    severity: 'blocking',
    code: fallbackCategory === 'serializer' ? 'KICAD_SERIALIZE_ERROR' : 'KICAD_PARSE_ERROR',
    category: fallbackCategory,
    message: error instanceof Error ? error.message : String(error),
    ...(details === undefined ? {} : { details })
  };
}

function providerUnavailableDiagnostic(providerId: KicadParseProviderId): KicadApiDiagnostic {
  return {
    severity: 'blocking',
    code: 'KICAD_PROVIDER_UNAVAILABLE',
    category: 'environment',
    message: `${providerId} is registered for evaluation/oracle use but is not available as a production parser provider yet.`,
    details: { providerId }
  };
}

function metadataOptions(options: KicadRuntimeParseOptions): Omit<KicadImportRequestDto, 'source'> {
  return {
    ...(options.fileName === undefined ? {} : { fileName: options.fileName }),
    ...(options.maxSourceBytes === undefined ? {} : { maxSourceBytes: options.maxSourceBytes })
  };
}

function safeSourceHash(source: string): string | undefined {
  try {
    return sourceHash(source);
  } catch {
    return undefined;
  }
}

function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}

function jsonFilename(fileName: string | undefined, fallback: string): string {
  return `${baseName(fileName ?? fallback, ['.json', '.kicad_sym', '.kicad_sch'])}.json`;
}

function baseName(input: string, extensionsToStrip: readonly string[]): string {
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

  return cleaned || 'artifact';
}
