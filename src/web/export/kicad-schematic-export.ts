import {
  parseKicadSchematic,
  serializeKicadSchematic,
  serializeSchematicJson,
  type KicadSchematic,
  type SchematicIR
} from '../../kicad/index.js';
import { renderSchematicToSvg, type SvgSchematicRenderOptions } from '../render/svg-schematic-renderer.js';
import {
  createWebExportPayload,
  downloadPayload,
  sanitizeExportBaseName,
  type WebExportPayload
} from './download.js';

export const KICAD_SCHEMATIC_EXPORT_MIME_TYPE = 'application/x-kicad-schematic;charset=utf-8';
export const KICAD_SCHEMATIC_JSON_EXPORT_MIME_TYPE = 'application/json;charset=utf-8';
export const KICAD_SCHEMATIC_SVG_EXPORT_MIME_TYPE = 'image/svg+xml;charset=utf-8';

export interface KicadSchematicExportOptions {
  readonly filename?: string;
}

export interface KicadSchematicJsonExportOptions extends KicadSchematicExportOptions {
  readonly space?: number;
}

export interface KicadSchematicSvgExportOptions extends KicadSchematicExportOptions, SvgSchematicRenderOptions {}

export interface KicadSchematicExportPayload extends WebExportPayload {}

export type KicadSchematicJsonExportPayload = KicadSchematicExportPayload;
export type KicadSchematicSvgExportPayload = KicadSchematicExportPayload;

// `.kicad_sch` 下载内容以 KiCad AST/CST 为来源，并在下载前重新解析一次。
// 若调用方传入的是编辑物化后的 AST，serializer 会输出当前编辑态而不是旧 sourceText。
/**
 * 创建 `.kicad_sch` 下载 payload，并用 schematic parser 复验 round-trip 输出。
 */
export function createKicadSchematicExportPayload(
  schematic: KicadSchematic,
  options: KicadSchematicExportOptions = {}
): KicadSchematicExportPayload {
  const content = serializeKicadSchematic(schematic, { trailingNewline: true });
  parseKicadSchematic(content);

  return createWebExportPayload<KicadSchematicExportPayload>({
    filename: createKicadSchematicExportFilename(options.filename),
    content,
    mimeType: KICAD_SCHEMATIC_EXPORT_MIME_TYPE
  });
}

/**
 * 创建 Schematic IR JSON 下载 payload，并确认输出 JSON 可解析。
 */
export function createKicadSchematicJsonExportPayload(
  ir: SchematicIR,
  options: KicadSchematicJsonExportOptions = {}
): KicadSchematicJsonExportPayload {
  const content = serializeSchematicJson(ir, options);
  JSON.parse(content);

  return createWebExportPayload<KicadSchematicJsonExportPayload>({
    filename: createKicadSchematicJsonExportFilename(options.filename),
    content,
    mimeType: KICAD_SCHEMATIC_JSON_EXPORT_MIME_TYPE
  });
}

/**
 * 创建 Schematic SVG 下载 payload，内容来自当前 IR 的 renderer 投影。
 */
export function createKicadSchematicSvgExportPayload(
  ir: SchematicIR,
  options: KicadSchematicSvgExportOptions = {}
): KicadSchematicSvgExportPayload {
  const content = renderSchematicToSvg(ir, options);

  return createWebExportPayload<KicadSchematicSvgExportPayload>({
    filename: createKicadSchematicSvgExportFilename(options.filename),
    content,
    mimeType: KICAD_SCHEMATIC_SVG_EXPORT_MIME_TYPE
  });
}

/**
 * 生成 `.kicad_sch` 文件名。
 */
export function createKicadSchematicExportFilename(requestedFilename?: string): string {
  return `${sanitizeSchematicExportBaseName(requestedFilename ?? 'schematic', ['.kicad_sch'])}.kicad_sch`;
}

/**
 * 生成 schematic JSON 文件名，并剥离重复扩展名。
 */
export function createKicadSchematicJsonExportFilename(requestedFilename?: string): string {
  return `${sanitizeSchematicExportBaseName(requestedFilename ?? 'schematic', ['.json', '.kicad_sch'])}.json`;
}

/**
 * 生成 schematic SVG 文件名，并剥离重复扩展名。
 */
export function createKicadSchematicSvgExportFilename(requestedFilename?: string): string {
  return `${sanitizeSchematicExportBaseName(requestedFilename ?? 'schematic', ['.svg', '.kicad_sch'])}.svg`;
}

/**
 * 触发浏览器下载 KiCad schematic 文件。
 */
export function downloadKicadSchematic(
  schematic: KicadSchematic,
  options: KicadSchematicExportOptions = {}
): KicadSchematicExportPayload {
  return downloadPayload(createKicadSchematicExportPayload(schematic, options));
}

/**
 * 触发浏览器下载 Schematic IR JSON 快照。
 */
export function downloadKicadSchematicJson(
  ir: SchematicIR,
  options: KicadSchematicJsonExportOptions = {}
): KicadSchematicJsonExportPayload {
  return downloadPayload(createKicadSchematicJsonExportPayload(ir, options));
}

/**
 * 触发浏览器下载 Schematic IR SVG 投影。
 */
export function downloadKicadSchematicSvg(
  ir: SchematicIR,
  options: KicadSchematicSvgExportOptions = {}
): KicadSchematicSvgExportPayload {
  return downloadPayload(createKicadSchematicSvgExportPayload(ir, options));
}

/**
 * 清理 schematic 下载基础名，保留最后路径片段并替换非法字符。
 */
function sanitizeSchematicExportBaseName(input: string, extensionsToStrip: readonly string[]): string {
  return sanitizeExportBaseName(input, extensionsToStrip, 'schematic');
}
