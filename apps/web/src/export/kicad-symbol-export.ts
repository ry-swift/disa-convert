import type { KicadSymbolLibrary, SymbolIR, SymbolLibraryIR } from '@kicad-interop/sdk';
import { renderSymbolLibraryToSvg } from '../renderers/svg-symbol-renderer.js';
import {
  createWebExportPayload,
  downloadPayload,
  downloadPayloads,
  sanitizeExportBaseName,
  type WebExportPayload
} from './download.js';

export const KICAD_SYMBOL_EXPORT_MIME_TYPE = 'application/x-kicad-symbol-library;charset=utf-8';
export const KICAD_SYMBOL_JSON_EXPORT_MIME_TYPE = 'application/json;charset=utf-8';
export const KICAD_SYMBOL_SVG_EXPORT_MIME_TYPE = 'image/svg+xml;charset=utf-8';
export const GSCH_SYMBOL_EXPORT_MIME_TYPE = 'application/x-gsch-symbol-library;charset=utf-8';
export const DISA_SYMBOL_JSON_EXPORT_MIME_TYPE = 'application/json;charset=utf-8';
export const DISA_SYMBOL_XML_EXPORT_MIME_TYPE = 'application/xml;charset=utf-8';

export interface KicadSymbolExportOptions {
  readonly filename?: string;
}

export interface KicadSymbolJsonExportOptions extends KicadSymbolExportOptions {
  readonly space?: number;
}

export interface GschSymbolExportOptions extends KicadSymbolExportOptions {}
export interface DisaSymbolJsonExportOptions extends KicadSymbolExportOptions {}
export interface DisaSymbolXmlExportOptions extends KicadSymbolExportOptions {}
export interface DisaSymbolBundleExportOptions extends KicadSymbolExportOptions {}
export interface KicadSymbolSvgExportOptions extends KicadSymbolExportOptions {}

export interface KicadSymbolExportPayload extends WebExportPayload {}
export interface GschSymbolExportPayload extends KicadSymbolExportPayload {}
export interface DisaSymbolJsonExportPayload extends KicadSymbolExportPayload {}
export interface DisaSymbolXmlExportPayload extends KicadSymbolExportPayload {}
export type DisaSymbolBundleExportPayload = DisaSymbolJsonExportPayload | DisaSymbolXmlExportPayload;

export function createKicadSymbolExportPayload(
  _library: KicadSymbolLibrary,
  _options: KicadSymbolExportOptions = {}
): KicadSymbolExportPayload {
  throw new Error('Native KiCad symbol export is provided by the Node KiCad API.');
}

export function createKicadSymbolExportFilename(
  library: Pick<KicadSymbolLibrary, 'symbols'>,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? library.symbols[0]?.name ?? 'symbol-library';
  return `${sanitizeKicadSymbolExportBaseName(baseName)}.kicad_sym`;
}

export function createKicadSymbolJsonExportPayload(
  library: SymbolLibraryIR,
  options: KicadSymbolJsonExportOptions = {}
): KicadSymbolExportPayload {
  const content = `${JSON.stringify(toJsonSafeValue(library), null, options.space ?? 2)}\n`;
  JSON.parse(content);
  return createWebExportPayload<KicadSymbolExportPayload>({
    filename: createKicadSymbolJsonExportFilename(library, options.filename),
    content,
    mimeType: KICAD_SYMBOL_JSON_EXPORT_MIME_TYPE
  });
}

export function createKicadSymbolJsonExportFilename(
  library: SymbolLibraryIR,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? library.symbols[0]?.name ?? 'symbol-library';
  return `${sanitizeSymbolExportBaseName(baseName, ['.json', '.kicad_sym'])}.json`;
}

export function createGschSymbolExportPayload(
  _library: SymbolLibraryIR,
  _options: GschSymbolExportOptions = {}
): GschSymbolExportPayload {
  throw new Error('GSch export is provided by the Node KiCad API.');
}

export function createDisaSymbolJsonExportPayloads(
  _library: SymbolLibraryIR,
  _options: DisaSymbolJsonExportOptions = {}
): readonly DisaSymbolJsonExportPayload[] {
  throw new Error('DISA JSON export is provided by the Node KiCad API.');
}

export function createDisaSymbolXmlExportPayloads(
  _library: SymbolLibraryIR,
  _options: DisaSymbolXmlExportOptions = {}
): readonly DisaSymbolXmlExportPayload[] {
  throw new Error('DISA XML export is provided by the Node KiCad API.');
}

export function createDisaSymbolBundleExportPayloads(
  library: SymbolLibraryIR,
  options: DisaSymbolBundleExportOptions = {}
): readonly DisaSymbolBundleExportPayload[] {
  return [
    ...createDisaSymbolXmlExportPayloads(library, options),
    ...createDisaSymbolJsonExportPayloads(library, options)
  ];
}

export function createDisaSymbolJsonExportFilename(symbol: Pick<SymbolIR, 'name'>, requestedFilename?: string): string {
  return `${sanitizeSymbolExportBaseName(requestedFilename ?? symbol.name, ['.json.dsym', '.dsym', '.json', '.kicad_sym'])}.json.dsym`;
}

export function createDisaSymbolXmlExportFilename(symbol: Pick<SymbolIR, 'name'>, requestedFilename?: string): string {
  return `${sanitizeSymbolExportBaseName(requestedFilename ?? symbol.name, ['.xml.dsym', '.json.dsym', '.dsym', '.xml', '.json', '.kicad_sym'])}.xml.dsym`;
}

export function createKicadSymbolSvgExportPayload(
  library: SymbolLibraryIR,
  options: KicadSymbolSvgExportOptions = {}
): KicadSymbolExportPayload {
  return createWebExportPayload<KicadSymbolExportPayload>({
    filename: createKicadSymbolSvgExportFilename(library, options.filename),
    content: renderSymbolLibraryToSvg(library),
    mimeType: KICAD_SYMBOL_SVG_EXPORT_MIME_TYPE
  });
}

export function createKicadSymbolSvgExportFilename(
  library: SymbolLibraryIR,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? library.symbols[0]?.name ?? 'symbol-library';
  return `${sanitizeSymbolExportBaseName(baseName, ['.svg', '.kicad_sym'])}.svg`;
}

export function sanitizeKicadSymbolExportBaseName(input: string): string {
  return sanitizeSymbolExportBaseName(input, ['.kicad_sym']);
}

export function downloadKicadSymbolLibrary(
  library: KicadSymbolLibrary,
  options: KicadSymbolExportOptions = {}
): KicadSymbolExportPayload {
  return downloadPayload(createKicadSymbolExportPayload(library, options));
}

export function downloadKicadSymbolJson(
  library: SymbolLibraryIR,
  options: KicadSymbolJsonExportOptions = {}
): KicadSymbolExportPayload {
  return downloadPayload(createKicadSymbolJsonExportPayload(library, options));
}

export function downloadGschSymbolLibrary(
  library: SymbolLibraryIR,
  options: GschSymbolExportOptions = {}
): GschSymbolExportPayload {
  return downloadPayload(createGschSymbolExportPayload(library, options));
}

export function downloadDisaSymbolJson(
  library: SymbolLibraryIR,
  options: DisaSymbolJsonExportOptions = {}
): readonly DisaSymbolJsonExportPayload[] {
  return downloadPayloads(createDisaSymbolJsonExportPayloads(library, options));
}

export function downloadDisaSymbolXml(
  library: SymbolLibraryIR,
  options: DisaSymbolXmlExportOptions = {}
): readonly DisaSymbolXmlExportPayload[] {
  return downloadPayloads(createDisaSymbolXmlExportPayloads(library, options));
}

export function downloadDisaSymbolBundle(
  library: SymbolLibraryIR,
  options: DisaSymbolBundleExportOptions = {}
): readonly DisaSymbolBundleExportPayload[] {
  return downloadPayloads(createDisaSymbolBundleExportPayloads(library, options));
}

export function downloadKicadSymbolSvg(
  library: SymbolLibraryIR,
  options: KicadSymbolSvgExportOptions = {}
): KicadSymbolExportPayload {
  return downloadPayload(createKicadSymbolSvgExportPayload(library, options));
}

function sanitizeSymbolExportBaseName(input: string, extensionsToStrip: readonly string[]): string {
  return sanitizeExportBaseName(input, extensionsToStrip, 'symbol-library');
}

function toJsonSafeValue(value: unknown): unknown {
  if (Array.isArray(value)) {
    return value.map(toJsonSafeValue);
  }
  if (!value || typeof value !== 'object') {
    return value;
  }
  return Object.fromEntries(Object.entries(value)
    .filter(([key]) => key !== 'source' && key !== 'sourceText' && key !== 'span' && key !== 'unknownEntries')
    .map(([key, child]) => [key, toJsonSafeValue(child)]));
}
