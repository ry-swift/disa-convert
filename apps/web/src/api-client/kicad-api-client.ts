import type {
  KicadApiTargetFormat,
  KicadArtifactDto,
  KicadExampleImportResultDto,
  KicadExamplesResultDto,
  KicadExportRequestDto,
  KicadExportResultDto,
  KicadImportResultDto,
  KicadParseProviderId,
  SchematicIR,
  SymbolLibraryIR
} from '@kicad-interop/sdk';
import { sanitizeExportBaseName, type WebExportPayload } from '../export/download.js';
import type { WebSymbolSourceFormatId } from '../symbol-workbench/symbol-format-registry.js';

export interface WebKicadImportPayload {
  readonly filename: string;
  readonly byteSize: number;
  readonly sourceFormat: WebSymbolSourceFormatId;
  readonly library: SymbolLibraryIR;
  readonly symbolCount: number;
  readonly diagnostics: KicadImportResultDto['diagnostics'];
  readonly parseProviderId: KicadParseProviderId;
  readonly sourceHash: string;
}

export class KicadApiClientError extends Error {
  readonly status: number;
  readonly result?: KicadImportResultDto | KicadExportResultDto;

  constructor(status: number, message: string, result?: KicadImportResultDto | KicadExportResultDto) {
    super(message);
    this.name = 'KicadApiClientError';
    this.status = status;
    if (result !== undefined) {
      this.result = result;
    }
  }
}

export function getKicadApiBase(): string {
  const value = import.meta.env.VITE_KICAD_API_BASE?.trim() ?? '';
  return value.replace(/\/+$/u, '');
}

export async function importKicadDocumentViaApi(
  source: string,
  filename: string
): Promise<KicadImportResultDto> {
  const response = await fetch(kicadApiUrl('/api/kicad/import'), {
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: JSON.stringify({ source, fileName: filename })
  });
  return parseApiResponse<KicadImportResultDto>(response);
}

export async function exportKicadArtifactViaApi(request: KicadExportRequestDto): Promise<KicadExportResultDto> {
  const response = await fetch(kicadApiUrl('/api/kicad/export'), {
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: JSON.stringify(request)
  });
  return parseApiResponse<KicadExportResultDto>(response);
}

export async function fetchKicadExamplesViaApi(): Promise<KicadExamplesResultDto> {
  const response = await fetch(kicadApiUrl('/api/kicad/examples'));
  if (!response.ok) {
    throw new KicadApiClientError(response.status, `KiCad API examples request failed with HTTP ${response.status}.`);
  }
  return await response.json() as KicadExamplesResultDto;
}

export async function loadKicadExampleDocumentViaApi(id: string): Promise<KicadExampleImportResultDto> {
  const response = await fetch(kicadApiUrl(`/api/kicad/examples/${encodeURIComponent(id)}`));
  return parseApiResponse<KicadExampleImportResultDto>(response);
}

export function importResultToSymbolWorkbenchPayload(
  result: Extract<KicadImportResultDto, { ok: true }>,
  source: string,
  filename: string
): WebKicadImportPayload {
  const document = result.document;
  if (document.kind !== 'symbol-library') {
    throw new KicadApiClientError(400, '当前 Web 符号工作台只能导入符号库文件，不能导入原理图文件。', result);
  }

  return {
    filename: sanitizeSymbolImportFilename(filename),
    byteSize: document.sourceBytes,
    sourceFormat: symbolSourceFormatFromSource(source),
    library: document.ir,
    symbolCount: document.ir.symbols.length,
    diagnostics: result.diagnostics,
    parseProviderId: result.parseProviderId,
    sourceHash: result.sourceHash
  };
}

export function apiArtifactToWebPayload(artifact: KicadArtifactDto): WebExportPayload {
  if (artifact.content === undefined) {
    throw new KicadApiClientError(500, 'API export did not include artifact content.');
  }
  return {
    filename: artifact.fileName,
    content: artifact.content,
    mimeType: artifact.contentType,
    sizeBytes: artifact.sizeBytes
  };
}

export function createApiExportRequest(input: {
  readonly kind: 'symbol-library';
  readonly ir: SymbolLibraryIR;
  readonly targetFormat: Extract<KicadApiTargetFormat, 'kicad-symbol-lib' | 'gsch-symbol-lib' | 'symbol-ir-json'>;
  readonly fileName?: string;
  readonly sourceText?: string;
} | {
  readonly kind: 'schematic';
  readonly ir: SchematicIR;
  readonly targetFormat: Extract<KicadApiTargetFormat, 'kicad-schematic' | 'schematic-ir-json'>;
  readonly fileName?: string;
  readonly sourceText?: string;
}): KicadExportRequestDto {
  return input;
}

function symbolSourceFormatFromSource(source: string): WebSymbolSourceFormatId {
  const trimmed = source.trimStart();
  if (trimmed.startsWith('(gsch_symbol_lib')) {
    return 'gsch-symbol-lib';
  }
  if (trimmed.startsWith('<')) {
    return 'disa-xml-dsym';
  }
  if (trimmed.startsWith('{')) {
    return 'disa-json-dsym';
  }
  return 'kicad-symbol-lib';
}

function sanitizeSymbolImportFilename(filename: string): string {
  return sanitizeExportBaseName(filename, [
    '.gsch_symbol_lib',
    '.kicad_sym',
    '.xml.dsym',
    '.json.dsym',
    '.dsym',
    '.xml',
    '.json'
  ], 'symbol-library');
}

async function parseApiResponse<TResult extends KicadImportResultDto | KicadExampleImportResultDto | KicadExportResultDto>(
  response: Response
): Promise<TResult> {
  const result = await response.json() as TResult;
  if (!response.ok || !result.ok) {
    throw new KicadApiClientError(
      response.status,
      result.diagnostics.find((diagnostic) => diagnostic.severity === 'blocking')?.message
        ?? result.diagnostics[0]?.message
        ?? `KiCad API request failed with HTTP ${response.status}.`,
      result
    );
  }
  return result;
}

function kicadApiUrl(path: string): string {
  return `${getKicadApiBase()}${path}`;
}
