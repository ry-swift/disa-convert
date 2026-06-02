import type {
  KicadExportRequestDto,
  KicadExportResultDto,
  KicadImportRequestDto,
  KicadImportResultDto,
  KicadParseProviderCapabilities,
  KicadParseProviderId,
  KicadRuntimeParseOptions,
  KicadValidateRequestDto,
  KicadValidateResultDto
} from '@kicad-interop/sdk';

export interface ParserProvider {
  readonly id: KicadParseProviderId;
  readonly capabilities: KicadParseProviderCapabilities;
  parseSymbolLibrary(source: string, options?: KicadRuntimeParseOptions): KicadImportResultDto;
  parseSchematic(source: string, options?: KicadRuntimeParseOptions): KicadImportResultDto;
  parse(request: KicadImportRequestDto): KicadImportResultDto;
  serialize(request: KicadExportRequestDto): KicadExportResultDto;
  validate(request: KicadValidateRequestDto): KicadValidateResultDto;
}

export const currentTypescriptCapabilities: KicadParseProviderCapabilities = {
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
  'cpp-native': {
    ...partialCapabilities,
    maturity: 'experimental'
  },
  'cpp-wasm': {
    ...partialCapabilities,
    maturity: 'experimental'
  },
  'kicadts-eval': {
    ...partialCapabilities,
    parseSchematic: true,
    maturity: 'experimental'
  },
  'kiutils-oracle': oracleCapabilities,
  'kicad-cli-oracle': oracleCapabilities
};

export function capabilitiesForProvider(providerId: KicadParseProviderId): KicadParseProviderCapabilities {
  return parserProviderCatalog[providerId] ?? partialCapabilities;
}
