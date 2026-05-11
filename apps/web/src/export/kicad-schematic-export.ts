import type { SchematicIR } from '@kicad-interop/sdk';
import { renderSchematicToSvg, type SvgSchematicRenderOptions } from '../renderers/svg-schematic-renderer.js';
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

/**
 * 创建 Schematic IR JSON 下载 payload，并确认输出 JSON 可解析。
 */
export function createKicadSchematicJsonExportPayload(
  ir: SchematicIR,
  options: KicadSchematicJsonExportOptions = {}
): KicadSchematicJsonExportPayload {
  const content = `${JSON.stringify(toJsonSafeValue(ir), null, options.space ?? 2)}\n`;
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
