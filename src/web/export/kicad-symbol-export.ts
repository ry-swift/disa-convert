import {
  parseKicadSymbolLibrary,
  serializeKicadSymbolLibrary,
  serializeSymbolLibraryJson,
  type KicadSymbolLibrary,
  type SymbolIR,
  type SymbolLibraryIR
} from '../../kicad/index.js';
import {
  DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE,
  collectDisaSymbolPackageDiagnostics,
  parseDisaSymbolPackageXml,
  serializeDisaSymbolPackageJson,
  serializeDisaSymbolPackageXml,
  toSymbolLibraryIRFromDisa,
  type DisaSymbolPackageDiagnostic,
  type DisaSymbolPackageJson,
  type DisaSymbolPackageParseResult
} from '../../disa/index.js';
import { renderSymbolLibraryToSvg, type SvgSymbolRenderOptions } from '../render/svg-symbol-renderer.js';

export const KICAD_SYMBOL_EXPORT_MIME_TYPE = 'application/x-kicad-symbol-library;charset=utf-8';
export const KICAD_SYMBOL_JSON_EXPORT_MIME_TYPE = 'application/json;charset=utf-8';
export const KICAD_SYMBOL_SVG_EXPORT_MIME_TYPE = 'image/svg+xml;charset=utf-8';
export const DISA_SYMBOL_JSON_EXPORT_MIME_TYPE = DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE;
export const DISA_SYMBOL_XML_EXPORT_MIME_TYPE = DISA_SYMBOL_PACKAGE_XML_MIME_TYPE;

// 浏览器导出选项：filename 只作为用户期望名称，最终仍会经过路径和非法字符清理。
export interface KicadSymbolExportOptions {
  readonly filename?: string;
}

// JSON 导出沿用同一组选项，但生成扩展名和 MIME 与 `.kicad_sym` 独立。
export type KicadSymbolJsonExportOptions = KicadSymbolExportOptions;
export type DisaSymbolJsonExportOptions = KicadSymbolExportOptions;
export type DisaSymbolXmlExportOptions = KicadSymbolExportOptions;

// SVG 导出可同时接收文件名选项和 renderer 选项，默认仍遵守 KiCad 可见性规则。
export interface KicadSymbolSvgExportOptions extends KicadSymbolExportOptions, SvgSymbolRenderOptions {}

// 下载 payload 是 Web 层公共契约，测试和 UI 都通过它确认文件名、MIME 与字节数。
export interface KicadSymbolExportPayload {
  readonly filename: string;
  readonly content: string;
  readonly mimeType: string;
  readonly sizeBytes: number;
}

export type KicadSymbolJsonExportPayload = KicadSymbolExportPayload;
export type KicadSymbolSvgExportPayload = KicadSymbolExportPayload;
export type DisaSymbolJsonExportPayload = KicadSymbolExportPayload;
export type DisaSymbolXmlExportPayload = KicadSymbolExportPayload;

export interface DisaSymbolImportPayload {
  readonly filename: string;
  readonly byteSize: number;
  readonly packageJson: DisaSymbolPackageJson;
  readonly library: SymbolLibraryIR;
  readonly symbolCount: number;
  readonly diagnostics: readonly DisaSymbolPackageDiagnostic[];
}

// Web 下载前统一生成 payload：这里复用 KiCad serializer，并立即重新解析输出，
// 防止浏览器把不可被 KiCad 语义层读取的内容交给用户下载。
/**
 * 创建 `.kicad_sym` 下载 payload，并用 parser 复验序列化结果。
 */
export function createKicadSymbolExportPayload(
  library: KicadSymbolLibrary,
  options: KicadSymbolExportOptions = {}
): KicadSymbolExportPayload {
  const content = serializeKicadSymbolLibrary(library, { trailingNewline: true });
  parseKicadSymbolLibrary(content);

  return {
    filename: createKicadSymbolExportFilename(library, options.filename),
    content,
    mimeType: KICAD_SYMBOL_EXPORT_MIME_TYPE,
    sizeBytes: new TextEncoder().encode(content).byteLength
  };
}

/**
 * 生成 KiCad 符号库文件名，优先使用用户传入名称，其次使用首个符号名。
 */
export function createKicadSymbolExportFilename(
  library: KicadSymbolLibrary,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? library.symbols[0]?.name ?? 'symbol-library';
  return `${sanitizeKicadSymbolExportBaseName(baseName)}.kicad_sym`;
}

// 生成 IR JSON 下载内容：先经过核心层稳定投影，再用 JSON.parse 做最后的可解析性护栏。
/**
 * 创建 Symbol IR JSON 下载 payload，并确认输出是可解析 JSON。
 */
export function createKicadSymbolJsonExportPayload(
  library: SymbolLibraryIR,
  options: KicadSymbolJsonExportOptions = {}
): KicadSymbolJsonExportPayload {
  const content = serializeSymbolLibraryJson(library);
  JSON.parse(content);

  return {
    filename: createKicadSymbolJsonExportFilename(library, options.filename),
    content,
    mimeType: KICAD_SYMBOL_JSON_EXPORT_MIME_TYPE,
    sizeBytes: new TextEncoder().encode(content).byteLength
  };
}

// DISA SymbolPackage JSON 按符号逐个导出，避免多符号库被合并成非标准单文件。
/**
 * 创建 DISA SymbolPackage `.json.dsym` 下载 payload 列表。
 *
 * @param library 当前 SymbolLibraryIR。
 * @param options 下载文件名选项；多符号库会优先使用各自 symbol 名称。
 * @returns 每个 symbol 一个 `.json.dsym` payload。
 */
export function createDisaSymbolJsonExportPayloads(
  library: SymbolLibraryIR,
  options: DisaSymbolJsonExportOptions = {}
): readonly DisaSymbolJsonExportPayload[] {
  if (library.symbols.length === 0) {
    throw new Error('Symbol IR library is empty');
  }

  const useRequestedFilename = library.symbols.length === 1;
  const singleSymbolOptions = useRequestedFilename && options.filename !== undefined
    ? { filename: options.filename }
    : {};
  return library.symbols.map((symbol) => createDisaSymbolJsonExportPayload(symbol, singleSymbolOptions));
}

/**
 * 创建单个 DISA SymbolPackage `.json.dsym` 下载 payload。
 */
export function createDisaSymbolJsonExportPayload(
  symbol: SymbolIR,
  options: DisaSymbolJsonExportOptions = {}
): DisaSymbolJsonExportPayload {
  const content = serializeDisaSymbolPackageJson(symbol);
  JSON.parse(content);

  return {
    filename: createDisaSymbolJsonExportFilename(symbol, options.filename),
    content,
    mimeType: DISA_SYMBOL_JSON_EXPORT_MIME_TYPE,
    sizeBytes: new TextEncoder().encode(content).byteLength
  };
}

// DISA XML DSYM 是主要互操作格式；和 JSON 一样按 symbol 独立生成对象池。
/**
 * 创建 DISA SymbolPackage `.xml.dsym` 下载 payload 列表。
 */
export function createDisaSymbolXmlExportPayloads(
  library: SymbolLibraryIR,
  options: DisaSymbolXmlExportOptions = {}
): readonly DisaSymbolXmlExportPayload[] {
  if (library.symbols.length === 0) {
    throw new Error('Symbol IR library is empty');
  }

  const useRequestedFilename = library.symbols.length === 1;
  const singleSymbolOptions = useRequestedFilename && options.filename !== undefined
    ? { filename: options.filename }
    : {};
  return library.symbols.map((symbol) => createDisaSymbolXmlExportPayload(symbol, singleSymbolOptions));
}

/**
 * 创建单个 DISA SymbolPackage `.xml.dsym` 下载 payload，并由 XML serializer 负责回读校验。
 */
export function createDisaSymbolXmlExportPayload(
  symbol: SymbolIR,
  options: DisaSymbolXmlExportOptions = {}
): DisaSymbolXmlExportPayload {
  const content = serializeDisaSymbolPackageXml(symbol);

  return {
    filename: createDisaSymbolXmlExportFilename(symbol, options.filename),
    content,
    mimeType: DISA_SYMBOL_XML_EXPORT_MIME_TYPE,
    sizeBytes: new TextEncoder().encode(content).byteLength
  };
}

// SVG 下载内容来自当前 SymbolLibraryIR 的确定性投影，不能绕过 renderer 直接拼接 UI DOM。
/**
 * 创建符号库 SVG 下载 payload，内容由 SVG renderer 从 IR 直接生成。
 */
export function createKicadSymbolSvgExportPayload(
  library: SymbolLibraryIR,
  options: KicadSymbolSvgExportOptions = {}
): KicadSymbolSvgExportPayload {
  const content = renderSymbolLibraryToSvg(library, options);

  return {
    filename: createKicadSymbolSvgExportFilename(library, options.filename),
    content,
    mimeType: KICAD_SYMBOL_SVG_EXPORT_MIME_TYPE,
    sizeBytes: new TextEncoder().encode(content).byteLength
  };
}

// JSON 文件名复用符号名兜底，并额外剥离 `.json` / `.kicad_sym`，避免生成重复扩展名。
/**
 * 生成 Symbol IR JSON 文件名，并避免重复扩展名。
 */
export function createKicadSymbolJsonExportFilename(
  library: SymbolLibraryIR,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? library.symbols[0]?.name ?? 'symbol-library';
  return `${sanitizeKicadSymbolJsonExportBaseName(baseName)}.json`;
}

/**
 * 生成 DISA SymbolPackage JSON 文件名，并兼容用户传入 `.json.dsym` 等后缀。
 */
export function createDisaSymbolJsonExportFilename(
  symbol: SymbolIR,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? symbol.name ?? 'symbol-package';
  return `${sanitizeDisaSymbolJsonExportBaseName(baseName)}.json.dsym`;
}

/**
 * 生成 DISA SymbolPackage XML 文件名，并兼容用户传入 `.xml.dsym` 等后缀。
 */
export function createDisaSymbolXmlExportFilename(
  symbol: SymbolIR,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? symbol.name ?? 'symbol-package';
  return `${sanitizeDisaSymbolXmlExportBaseName(baseName)}.xml.dsym`;
}

/**
 * 生成 SVG 文件名，并兼容用户传入 `.svg` 或 `.kicad_sym` 后缀。
 */
export function createKicadSymbolSvgExportFilename(
  library: SymbolLibraryIR,
  requestedFilename?: string
): string {
  const baseName = requestedFilename ?? library.symbols[0]?.name ?? 'symbol-library';
  return `${sanitizeSymbolExportBaseName(baseName, ['.svg', '.kicad_sym'])}.svg`;
}

/**
 * 清理 `.kicad_sym` 导出基础文件名。
 */
export function sanitizeKicadSymbolExportBaseName(input: string): string {
  return sanitizeSymbolExportBaseName(input, ['.kicad_sym']);
}

/**
 * 清理 JSON 导出基础文件名。
 */
function sanitizeKicadSymbolJsonExportBaseName(input: string): string {
  return sanitizeSymbolExportBaseName(input, ['.json', '.kicad_sym']);
}

/**
 * 清理 DISA `.json.dsym` 导出基础文件名。
 */
function sanitizeDisaSymbolJsonExportBaseName(input: string): string {
  return sanitizeSymbolExportBaseName(input, ['.json.dsym', '.dsym', '.json', '.kicad_sym']);
}

/**
 * 清理 DISA `.xml.dsym` 导出基础文件名。
 */
function sanitizeDisaSymbolXmlExportBaseName(input: string): string {
  return sanitizeSymbolExportBaseName(input, ['.xml.dsym', '.json.dsym', '.dsym', '.xml', '.json', '.kicad_sym']);
}

/**
 * 解析 Web 导入的 DISA DSYM 文本，返回可直接进入工作台的 SymbolLibraryIR。
 */
export function parseDisaSymbolImportContent(content: string, filename = 'symbol-package.dsym'): DisaSymbolImportPayload {
  const parseResult = parseDisaSymbolPackageContent(content);
  const importResult = toSymbolLibraryIRFromDisa(parseResult.packageJson);
  const diagnostics = [...parseResult.diagnostics, ...importResult.diagnostics];

  return {
    filename: createDisaSymbolImportFilename(filename),
    byteSize: new TextEncoder().encode(content).byteLength,
    packageJson: parseResult.packageJson,
    library: importResult.library,
    symbolCount: importResult.library.symbols.length,
    diagnostics
  };
}

/**
 * 从浏览器 File 对象解析 DISA DSYM；此函数只读取内容，不碰 UI 状态。
 */
export async function createDisaSymbolImportPayload(file: File): Promise<DisaSymbolImportPayload> {
  return parseDisaSymbolImportContent(await file.text(), file.name);
}

function parseDisaSymbolPackageContent(content: string): DisaSymbolPackageParseResult {
  if (content.trimStart().startsWith('<')) {
    return parseDisaSymbolPackageXml(content);
  }

  try {
    const parsed = JSON.parse(content) as DisaSymbolPackageJson;
    return {
      packageJson: parsed,
      diagnostics: collectDisaSymbolPackageDiagnostics(parsed)
    };
  } catch (error) {
    const message = error instanceof Error ? error.message : '未知错误';
    return {
      packageJson: {},
      diagnostics: [{
        severity: 'blocking',
        code: 'INVALID_JSON',
        message: `DISA JSON DSYM 解析失败：${message}`
      }]
    };
  }
}

function createDisaSymbolImportFilename(filename: string): string {
  return sanitizeSymbolExportBaseName(filename, ['.xml.dsym', '.json.dsym', '.dsym', '.xml', '.json']);
}

// 文件名清理只保留最后一个路径片段，并规整空白、非法字符和首尾分隔符。
/**
 * 规范化下载文件基础名，防止路径片段、控制字符和非法文件名字符进入下载属性。
 */
function sanitizeSymbolExportBaseName(input: string, extensionsToStrip: readonly string[]): string {
  const lastPathSegment = input.trim().split(/[\\/]/).filter(Boolean).at(-1) ?? '';
  const withoutExtension = stripKnownExtension(lastPathSegment, extensionsToStrip);
  const cleaned = withoutExtension
    .normalize('NFKC')
    .replace(/[<>:"|?*\u0000-\u001f]/g, '-')
    .replace(/\s+/g, '_')
    .replace(/_+/g, '_')
    .replace(/-+/g, '-')
    .replace(/^[._-]+|[._-]+$/g, '');

  return cleaned || 'symbol-library';
}

/**
 * 剥离已知扩展名，大小写不敏感，避免最终文件名出现双扩展。
 */
function stripKnownExtension(input: string, extensionsToStrip: readonly string[]): string {
  const matchedExtension = extensionsToStrip.find((extension) => input.toLowerCase().endsWith(extension));
  return matchedExtension ? input.slice(0, -matchedExtension.length) : input;
}

// `.kicad_sym` 下载入口保留原有链路：内容来自 KiCad serializer，并已在 payload 层重新解析。
/**
 * 触发浏览器下载 `.kicad_sym` 文件，并返回实际下载 payload。
 */
export function downloadKicadSymbolLibrary(
  library: KicadSymbolLibrary,
  options: KicadSymbolExportOptions = {}
): KicadSymbolExportPayload {
  const payload = createKicadSymbolExportPayload(library, options);
  const blob = new Blob([payload.content], { type: payload.mimeType });
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = payload.filename;
  link.rel = 'noopener';
  link.style.display = 'none';

  try {
    const parent = document.body ?? document.documentElement;
    parent.appendChild(link);
    link.click();
  } finally {
    link.remove();
    URL.revokeObjectURL(url);
  }

  return payload;
}

// JSON 下载入口直接消费 SymbolLibraryIR，确保导出的就是当前 Web 编辑态快照。
/**
 * 触发浏览器下载 Symbol IR JSON 快照。
 */
export function downloadKicadSymbolJson(
  library: SymbolLibraryIR,
  options: KicadSymbolJsonExportOptions = {}
): KicadSymbolJsonExportPayload {
  const payload = createKicadSymbolJsonExportPayload(library, options);
  const blob = new Blob([payload.content], { type: payload.mimeType });
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = payload.filename;
  link.rel = 'noopener';
  link.style.display = 'none';

  try {
    const parent = document.body ?? document.documentElement;
    parent.appendChild(link);
    link.click();
  } finally {
    link.remove();
    URL.revokeObjectURL(url);
  }

  return payload;
}

// DISA 下载入口保持每个 symbol 一个文件；多符号库会连续触发多个浏览器下载。
/**
 * 触发浏览器下载 DISA SymbolPackage `.json.dsym` 文件，并返回全部 payload。
 */
export function downloadDisaSymbolJson(
  library: SymbolLibraryIR,
  options: DisaSymbolJsonExportOptions = {}
): readonly DisaSymbolJsonExportPayload[] {
  const payloads = createDisaSymbolJsonExportPayloads(library, options);

  for (const payload of payloads) {
    const blob = new Blob([payload.content], { type: payload.mimeType });
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = payload.filename;
    link.rel = 'noopener';
    link.style.display = 'none';

    try {
      const parent = document.body ?? document.documentElement;
      parent.appendChild(link);
      link.click();
    } finally {
      link.remove();
      URL.revokeObjectURL(url);
    }
  }

  return payloads;
}

// DISA XML 下载入口保持每个 symbol 一个文件；多符号库会连续触发多个浏览器下载。
/**
 * 触发浏览器下载 DISA SymbolPackage `.xml.dsym` 文件，并返回全部 payload。
 */
export function downloadDisaSymbolXml(
  library: SymbolLibraryIR,
  options: DisaSymbolXmlExportOptions = {}
): readonly DisaSymbolXmlExportPayload[] {
  const payloads = createDisaSymbolXmlExportPayloads(library, options);

  for (const payload of payloads) {
    const blob = new Blob([payload.content], { type: payload.mimeType });
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = payload.filename;
    link.rel = 'noopener';
    link.style.display = 'none';

    try {
      const parent = document.body ?? document.documentElement;
      parent.appendChild(link);
      link.click();
    } finally {
      link.remove();
      URL.revokeObjectURL(url);
    }
  }

  return payloads;
}

// SVG 下载入口复用统一 payload 和临时 Blob 链路，避免 UI 组件直接操作文件内容。
/**
 * 触发浏览器下载 Symbol IR 的 SVG 投影。
 */
export function downloadKicadSymbolSvg(
  library: SymbolLibraryIR,
  options: KicadSymbolSvgExportOptions = {}
): KicadSymbolSvgExportPayload {
  const payload = createKicadSymbolSvgExportPayload(library, options);
  const blob = new Blob([payload.content], { type: payload.mimeType });
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = payload.filename;
  link.rel = 'noopener';
  link.style.display = 'none';

  try {
    const parent = document.body ?? document.documentElement;
    parent.appendChild(link);
    link.click();
  } finally {
    link.remove();
    URL.revokeObjectURL(url);
  }

  return payload;
}
