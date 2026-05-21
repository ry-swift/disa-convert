import { parseKicadDocumentRoot } from '@kicad-interop/core';
import {
  parseGschSymbolLibrary,
  parseKicadSymbolLibrary,
  parseDisaSymbolPackageJson,
  parseDisaSymbolPackageXml,
  toSymbolLibraryIR,
  toSymbolLibraryIRFromDisa
} from '@kicad-interop/symbol';
import { parseKicadSchematic, toSchematicIR } from '@kicad-interop/schematic';
import {
  byteLength,
  createDiagnostic,
  diagnosticFromError,
  disaDiagnosticToSdk,
  looksLikeXml,
  schematicMetrics,
  symbolMetrics
} from './sdk-diagnostics.js';
import type {
  KicadSdkConvertResult,
  KicadSdkConversionTarget,
  KicadSdkDiagnostic,
  KicadSdkDocument,
  KicadSdkInspectOptions,
  KicadSdkInspectResult,
  KicadSdkParseOptions,
  KicadSdkParseResult
} from './sdk-types.js';

/**
 * 快速识别输入格式、文档种类和规模指标。
 *
 * 该入口不会触发下载、写文件或外部命令，适合 Web Worker、Node API 和 PC sidecar 在
 * 真正导入前做格式路由与资源限制判断。
 */
export function inspectKicadSdkSource(source: string, options: KicadSdkInspectOptions = {}): KicadSdkInspectResult {
  const result = parseKicadSdkDocument(source, options);
  if (!result.ok) {
    return {
      ok: false,
      diagnostics: result.diagnostics,
      ...(result.metrics === undefined ? {} : { metrics: result.metrics })
    };
  }

  return {
    ok: true,
    formatId: result.document.formatId,
    kind: result.document.kind,
    metrics: result.metrics,
    diagnostics: result.diagnostics
  };
}

/**
 * 执行跨端 SDK parse -> IR 流程，并以 discriminated union 返回结构化 diagnostics。
 */
export function parseKicadSdkDocument(source: string, options: KicadSdkParseOptions = {}): KicadSdkParseResult {
  const format = options.format ?? 'auto';
  if (format === 'disa-json-dsym') {
    return parseDisaJsonSdkDocument(source);
  }

  if (format === 'disa-xml-dsym') {
    return parseDisaXmlSdkDocument(source);
  }

  if (format === 'kicad-symbol-lib') {
    return parseKicadSymbolSdkDocument(source, options);
  }

  if (format === 'gsch-symbol-lib') {
    return parseGschSymbolSdkDocument(source, options);
  }

  if (format === 'kicad-schematic') {
    return parseKicadSchematicSdkDocument(source, options);
  }

  try {
    const root = parseKicadDocumentRoot(source, options);
    if (root.kind === 'symbol-library') {
      return root.formatId === 'gsch-symbol-lib'
        ? parseGschSymbolSdkDocument(source, options)
        : parseKicadSymbolSdkDocument(source, options);
    }
    return parseKicadSchematicSdkDocument(source, options);
  } catch (error) {
    if (looksLikeDisaJson(source, options.fileName)) {
      return parseDisaJsonSdkDocument(source);
    }
    if (looksLikeXml(source)) {
      return parseDisaXmlSdkDocument(source);
    }
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, 'auto')]
    };
  }
}

/**
 * 将已解析 SDK 文档转换为调用方请求的 IR 类型。
 */
export function convertKicadSdkDocument(
  document: KicadSdkDocument,
  target: KicadSdkConversionTarget = document.kind === 'symbol-library' ? 'symbol-library-ir' : 'schematic-ir'
): KicadSdkConvertResult {
  if (target === 'symbol-library-ir' && document.kind === 'symbol-library') {
    return {
      ok: true,
      target,
      value: document.ir,
      diagnostics: []
    };
  }

  if (target === 'schematic-ir' && document.kind === 'schematic') {
    return {
      ok: true,
      target,
      value: document.ir,
      diagnostics: []
    };
  }

  return {
    ok: false,
    target,
    diagnostics: [createDiagnostic({
      severity: 'blocking',
      code: 'UNSUPPORTED_CONVERSION',
      message: `Document kind ${document.kind} cannot convert to ${target}.`
    })]
  };
}

function parseKicadSymbolSdkDocument(source: string, options: KicadSdkParseOptions): KicadSdkParseResult {
  try {
    const ast = parseKicadSymbolLibrary(source);
    const ir = toSymbolLibraryIR(ast);
    const diagnostics: readonly KicadSdkDiagnostic[] = [];
    const metrics = symbolMetrics(byteLength(source), ir, diagnostics);
    return {
      ok: true,
      document: {
        kind: 'symbol-library',
        formatId: 'kicad-symbol-lib',
        ast,
        ir,
        metrics,
        diagnostics
      },
      diagnostics,
      metrics
    };
  } catch (error) {
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, options.format ?? 'kicad-symbol-lib')]
    };
  }
}

function parseGschSymbolSdkDocument(source: string, options: KicadSdkParseOptions): KicadSdkParseResult {
  try {
    const ast = parseGschSymbolLibrary(source, options);
    const ir = toSymbolLibraryIR(ast);
    const diagnostics: readonly KicadSdkDiagnostic[] = [];
    const metrics = symbolMetrics(byteLength(source), ir, diagnostics);
    return {
      ok: true,
      document: {
        kind: 'symbol-library',
        formatId: 'gsch-symbol-lib',
        ast,
        ir,
        metrics,
        diagnostics
      },
      diagnostics,
      metrics
    };
  } catch (error) {
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, options.format ?? 'gsch-symbol-lib')]
    };
  }
}

function parseKicadSchematicSdkDocument(source: string, options: KicadSdkParseOptions): KicadSdkParseResult {
  try {
    const ast = parseKicadSchematic(source, options);
    const ir = toSchematicIR(ast);
    const diagnostics: readonly KicadSdkDiagnostic[] = [];
    const metrics = schematicMetrics(byteLength(source), ir, diagnostics);
    return {
      ok: true,
      document: {
        kind: 'schematic',
        formatId: 'kicad-schematic',
        ast,
        ir,
        metrics,
        diagnostics
      },
      diagnostics,
      metrics
    };
  } catch (error) {
    return {
      ok: false,
      diagnostics: [diagnosticFromError(error, options.format ?? 'kicad-schematic')]
    };
  }
}

function parseDisaJsonSdkDocument(source: string): KicadSdkParseResult {
  const parsed = parseDisaSymbolPackageJson(source);
  const imported = toSymbolLibraryIRFromDisa(parsed.packageJson);
  const diagnostics = [
    ...parsed.diagnostics.map(disaDiagnosticToSdk),
    ...imported.diagnostics.map(disaDiagnosticToSdk)
  ];
  const metrics = symbolMetrics(byteLength(source), imported.library, diagnostics);
  if (diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')) {
    return {
      ok: false,
      diagnostics,
      metrics
    };
  }

  return {
    ok: true,
    document: {
      kind: 'symbol-library',
      formatId: 'disa-json-dsym',
      disaPackageJson: parsed.packageJson,
      ir: imported.library,
      metrics,
      diagnostics
    },
    diagnostics,
    metrics
  };
}

function parseDisaXmlSdkDocument(source: string): KicadSdkParseResult {
  const parsed = parseDisaSymbolPackageXml(source);
  const imported = toSymbolLibraryIRFromDisa(parsed.packageJson);
  const diagnostics = [
    ...parsed.diagnostics.map(disaDiagnosticToSdk),
    ...imported.diagnostics.map(disaDiagnosticToSdk)
  ];
  const metrics = symbolMetrics(byteLength(source), imported.library, diagnostics);
  if (diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')) {
    return {
      ok: false,
      diagnostics,
      metrics
    };
  }

  return {
    ok: true,
    document: {
      kind: 'symbol-library',
      formatId: 'disa-xml-dsym',
      disaPackageJson: parsed.packageJson,
      ir: imported.library,
      metrics,
      diagnostics
    },
    diagnostics,
    metrics
  };
}

function looksLikeDisaJson(source: string, fileName?: string): boolean {
  if (fileName?.toLowerCase().endsWith('.json.dsym')) {
    return true;
  }
  return source.trimStart().startsWith('{');
}
