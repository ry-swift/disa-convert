import { createHash } from 'node:crypto';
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
  parseKicadRuntimeDocument,
  type KicadApiDiagnostic,
  type KicadApiDiagnosticCategory,
  type KicadExportRequestDto,
  type KicadExportResultDto,
  type KicadImportRequestDto,
  type KicadImportResultDto,
  type KicadParseProviderCapabilities,
  type KicadParseProviderId,
  type KicadRuntimeMetrics,
  type KicadRuntimeParseOptions,
  type KicadValidateRequestDto,
  type KicadValidateResultDto
} from '@kicad-interop/sdk';
import {
  capabilitiesForProvider,
  currentTypescriptCapabilities,
  parserProviderCatalog,
  type ParserProvider
} from './parser-provider-catalog.js';
import { createExportArtifact } from './parser-provider-export.js';

export const KICAD_API_DEFAULT_MAX_SOURCE_BYTES = 10 * 1024 * 1024;
export { parserProviderCatalog, type ParserProvider } from './parser-provider-catalog.js';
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
  const capabilities = capabilitiesForProvider(providerId);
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
  const capabilities = capabilitiesForProvider(providerId);
  if (providerId !== 'current-typescript') {
    return failedImport(providerId, capabilities, [providerUnavailableDiagnostic(providerId)], safeSourceHash(request.source));
  }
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
  const capabilities = capabilitiesForProvider(providerId);
  if (providerId !== 'current-typescript') {
    return failedExport(providerId, capabilities, [providerUnavailableDiagnostic(providerId)]);
  }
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
  const capabilities = capabilitiesForProvider(providerId);
  if (providerId !== 'current-typescript') {
    return failedValidate(providerId, capabilities, [providerUnavailableDiagnostic(providerId)]);
  }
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
