import {
  parseKicadSymbolLibrary,
  serializeKicadSymbolLibrary,
  serializeSymbolLibraryJson,
  type KicadSymbolLibrary,
  type SymbolLibraryIR
} from '../../kicad/index.js';
import { renderSymbolLibraryToSvg, type SvgSymbolRenderOptions } from '../render/svg-symbol-renderer.js';

export const KICAD_SYMBOL_EXPORT_MIME_TYPE = 'application/x-kicad-symbol-library;charset=utf-8';
export const KICAD_SYMBOL_JSON_EXPORT_MIME_TYPE = 'application/json;charset=utf-8';
export const KICAD_SYMBOL_SVG_EXPORT_MIME_TYPE = 'image/svg+xml;charset=utf-8';

// 浏览器导出选项：filename 只作为用户期望名称，最终仍会经过路径和非法字符清理。
export interface KicadSymbolExportOptions {
  readonly filename?: string;
}

// JSON 导出沿用同一组选项，但生成扩展名和 MIME 与 `.kicad_sym` 独立。
export type KicadSymbolJsonExportOptions = KicadSymbolExportOptions;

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
