import { getParserProvider } from './parser-provider.js';
import type {
  KicadApiDiagnostic,
  KicadExportRequestDto,
  KicadExportResultDto,
  KicadImportRequestDto,
  KicadImportResultDto,
  KicadParseProviderCapabilities,
  KicadValidateRequestDto,
  KicadValidateResultDto
} from '@kicad-interop/sdk';

export type KicadWorkerTask =
  | {
      readonly kind: 'import';
      readonly request: KicadImportRequestDto;
    }
  | {
      readonly kind: 'export';
      readonly request: KicadExportRequestDto;
    }
  | {
      readonly kind: 'validate';
      readonly request: KicadValidateRequestDto;
    };

export type KicadWorkerResult =
  | KicadImportResultDto
  | KicadExportResultDto
  | KicadValidateResultDto;

const failedWorkerCapabilities: KicadParseProviderCapabilities = {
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

export function runKicadWorkerTask(task: KicadWorkerTask): KicadWorkerResult {
  const provider = getParserProvider(task.request.providerId);
  switch (task.kind) {
    case 'import':
      return provider.parse(task.request);
    case 'export':
      return provider.serialize(task.request);
    case 'validate':
      return provider.validate(task.request);
  }
}

export function createKicadWorkerFailureResult(code: string, message: string): KicadWorkerResult {
  const diagnostic: KicadApiDiagnostic = {
    severity: 'blocking',
    code,
    category: 'environment',
    message
  };
  return {
    ok: false,
    parseProviderId: 'current-typescript',
    capabilities: failedWorkerCapabilities,
    diagnostics: [diagnostic]
  };
}
