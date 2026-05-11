const SYMBOL_IR_JSON_CONTENT_TYPE = 'application/json;charset=utf-8';
const SYMBOL_SVG_CONTENT_TYPE = 'image/svg+xml;charset=utf-8';
const KICAD_SYMBOL_LIBRARY_CONTENT_TYPE = 'application/x-kicad-symbol-library;charset=utf-8';
const GSCH_SYMBOL_LIBRARY_CONTENT_TYPE = 'application/x-gsch-symbol-library;charset=utf-8';
const DISA_SYMBOL_PACKAGE_XML_MIME_TYPE = 'application/xml;charset=utf-8';
const DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE = 'application/json;charset=utf-8';

export type WebSymbolArtifactFormatId =
  | 'kicad-symbol-lib'
  | 'gsch-symbol-lib'
  | 'symbol-ir-json'
  | 'symbol-svg'
  | 'disa-xml-dsym'
  | 'disa-json-dsym';

export type WebSymbolSourceFormatId =
  | 'kicad-symbol-lib'
  | 'gsch-symbol-lib'
  | 'disa-xml-dsym'
  | 'disa-json-dsym';

export interface SymbolExportFormat {
  readonly target: string;
  readonly label: string;
  readonly buttonLabel: string;
  readonly artifactFormat?: WebSymbolArtifactFormatId;
  readonly sourceFormat?: WebSymbolSourceFormatId;
  readonly extensions: readonly string[];
  readonly contentTypes: readonly string[];
}

export const SYMBOL_EXPORT_FORMATS = [
  {
    target: 'symbol-kicad',
    label: '.kicad_sym',
    buttonLabel: '导出',
    artifactFormat: 'kicad-symbol-lib',
    sourceFormat: 'kicad-symbol-lib',
    extensions: ['.kicad_sym'],
    contentTypes: [KICAD_SYMBOL_LIBRARY_CONTENT_TYPE]
  },
  {
    target: 'symbol-gsch',
    label: 'GSch',
    buttonLabel: '导出 GSch',
    artifactFormat: 'gsch-symbol-lib',
    sourceFormat: 'gsch-symbol-lib',
    extensions: ['.gsch_symbol_lib'],
    contentTypes: [GSCH_SYMBOL_LIBRARY_CONTENT_TYPE]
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

// 原生文件选择器无法用扩展名/MIME 可靠匹配无扩展名文本文件，因此不在 UI 层做 accept 限制；
// 真实安全边界保留在导入解析器中，由内容级格式识别和 blocking 诊断决定是否替换当前符号库。
export const SYMBOL_IMPORT_ACCEPT = '';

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
  sourceFormat: WebSymbolSourceFormatId
): SymbolExportTarget {
  return SYMBOL_EXPORT_FORMATS.find((format) =>
    'sourceFormat' in format && format.sourceFormat === sourceFormat
  )?.target ?? 'symbol-kicad';
}
