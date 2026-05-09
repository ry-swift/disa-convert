import type { KicadSdkArtifactFormatId, KicadSdkSourceFormatId } from '../../sdk.js';
import {
  GSCH_SYMBOL_LIBRARY_DIALECT,
  KICAD_SYMBOL_LIBRARY_DIALECT
} from '../../kicad/index.js';
import {
  DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE
} from '../../disa/index.js';

const SYMBOL_IR_JSON_CONTENT_TYPE = 'application/json;charset=utf-8';
const SYMBOL_SVG_CONTENT_TYPE = 'image/svg+xml;charset=utf-8';

export interface SymbolExportFormat {
  readonly target: string;
  readonly label: string;
  readonly buttonLabel: string;
  readonly artifactFormat?: KicadSdkArtifactFormatId | 'symbol-svg';
  readonly sourceFormat?: KicadSdkSourceFormatId | 'disa-json-dsym';
  readonly extensions: readonly string[];
  readonly contentTypes: readonly string[];
}

export const SYMBOL_EXPORT_FORMATS = [
  {
    target: 'symbol-kicad',
    label: KICAD_SYMBOL_LIBRARY_DIALECT.primaryExtension,
    buttonLabel: '导出',
    artifactFormat: 'kicad-symbol-lib',
    sourceFormat: 'kicad-symbol-lib',
    extensions: KICAD_SYMBOL_LIBRARY_DIALECT.extensions,
    contentTypes: [KICAD_SYMBOL_LIBRARY_DIALECT.contentType]
  },
  {
    target: 'symbol-gsch',
    label: 'GSch',
    buttonLabel: '导出 GSch',
    artifactFormat: 'gsch-symbol-lib',
    sourceFormat: 'gsch-symbol-lib',
    extensions: GSCH_SYMBOL_LIBRARY_DIALECT.extensions,
    contentTypes: [GSCH_SYMBOL_LIBRARY_DIALECT.contentType]
  },
  {
    target: 'symbol-disa',
    label: 'DISA',
    buttonLabel: '导出 XML+JSON',
    artifactFormat: 'disa-xml-dsym',
    sourceFormat: 'disa-xml-dsym',
    extensions: ['.xml.dsym', '.json.dsym', '.dsym', '.xml', '.json'],
    contentTypes: [DISA_SYMBOL_PACKAGE_XML_MIME_TYPE, DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE]
  },
  {
    target: 'symbol-json',
    label: 'JSON',
    buttonLabel: '导出',
    artifactFormat: 'symbol-ir-json',
    extensions: ['.json'],
    contentTypes: [SYMBOL_IR_JSON_CONTENT_TYPE]
  },
  {
    target: 'symbol-svg',
    label: 'SVG',
    buttonLabel: '导出 SVG',
    artifactFormat: 'symbol-svg',
    extensions: ['.svg'],
    contentTypes: [SYMBOL_SVG_CONTENT_TYPE]
  }
] as const satisfies readonly SymbolExportFormat[];

export type SymbolExportTarget = (typeof SYMBOL_EXPORT_FORMATS)[number]['target'];

export const SYMBOL_IMPORT_ACCEPT = acceptedSymbolImportExtensions(SYMBOL_EXPORT_FORMATS);

/**
 * 按导出 target 查找 Web 格式声明；新增格式只需扩展 registry。
 */
export function getSymbolExportFormat(target: SymbolExportTarget): (typeof SYMBOL_EXPORT_FORMATS)[number] {
  const format = SYMBOL_EXPORT_FORMATS.find((item) => item.target === target);
  if (!format) {
    throw new Error(`Unsupported symbol export target ${target}`);
  }
  return format;
}

/**
 * 将 SDK 识别出的来源格式映射回 Web 默认导出目标，保证导入后的 round-trip 入口一致。
 */
export function symbolExportTargetForSourceFormat(
  sourceFormat: KicadSdkSourceFormatId | 'disa-json-dsym'
): SymbolExportTarget {
  return SYMBOL_EXPORT_FORMATS.find((format) =>
    'sourceFormat' in format && format.sourceFormat === sourceFormat
  )?.target ?? 'symbol-kicad';
}

function acceptedSymbolImportExtensions(formats: readonly SymbolExportFormat[]): string {
  const sourceFormats = formats.filter((format) => 'sourceFormat' in format && format.sourceFormat !== undefined);
  const importHints = sourceFormats.flatMap((format) => [
    ...format.extensions,
    ...format.contentTypes
  ]);

  return [...new Set([...importHints, 'text/plain'])].join(',');
}
