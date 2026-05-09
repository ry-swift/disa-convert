import { type SExprNode } from '../sexpr/index.js';
import { parseKicadDocumentRoot } from './document.js';
import { parseSymbolLibraryByDialect } from './gsch-symbol-library.js';
import { toSymbolLibraryIR } from './ir.js';
import { toSchematicIR } from './schematic-ir.js';
import { parseKicadSchematicCst } from './schematic-parser.js';
import type {
  KicadRuntimeDocument,
  KicadRuntimeParseOptions,
  KicadSchematicRuntimeDocument,
  KicadSchematicRuntimeMetrics,
  KicadSymbolLibraryRuntimeDocument,
  KicadSymbolLibraryRuntimeMetrics
} from './runtime-contracts.js';

export type { KicadRuntimeDocument, KicadRuntimeMetrics, KicadRuntimeParseOptions } from './runtime-contracts.js';
export * from './runtime-contracts.js';

export type KicadRuntimeInputErrorCode = 'KICAD_INPUT_TOO_LARGE';

export class KicadRuntimeInputError extends Error {
  readonly code: KicadRuntimeInputErrorCode;
  readonly maxSourceBytes: number;
  readonly sourceBytes: number;

  constructor(code: KicadRuntimeInputErrorCode, maxSourceBytes: number, sourceBytes: number) {
    super(`KiCad input exceeds ${maxSourceBytes} bytes`);
    this.name = 'KicadRuntimeInputError';
    this.code = code;
    this.maxSourceBytes = maxSourceBytes;
    this.sourceBytes = sourceBytes;
  }
}

/**
 * 解析 KiCad 文件并返回可跨 API、后台 Worker 或浏览器 Worker 传递的运行时文档。
 *
 * 该边界只暴露 IR 和规模度量，不把 CST/AST 的 `source` 节点泄漏给上层接口；
 * 后续服务化时可直接复用同一入口做导入、排队路由和资源保护。
 */
export function parseKicadRuntimeDocument(
  source: string,
  options: KicadRuntimeParseOptions = {}
): KicadRuntimeDocument {
  const sourceBytes = byteLength(source);
  if (options.maxSourceBytes !== undefined && sourceBytes > options.maxSourceBytes) {
    throw new KicadRuntimeInputError('KICAD_INPUT_TOO_LARGE', options.maxSourceBytes, sourceBytes);
  }

  const parseOptions = options.maxInputBytes === undefined && options.maxSourceBytes !== undefined
    ? { ...options, maxInputBytes: options.maxSourceBytes }
    : options;
  const rootDocument = parseKicadDocumentRoot(source, parseOptions);
  const sexprNodeCount = countSexprNodes(rootDocument.root);

  if (rootDocument.kind === 'symbol-library') {
    const parsed = parseSymbolLibraryByDialect(source, parseOptions);
    const ir = toSymbolLibraryIR(parsed.library);
    const metrics: KicadSymbolLibraryRuntimeMetrics = {
      kind: 'symbol-library',
      sourceBytes,
      sexprNodeCount,
      symbolDefinitionCount: ir.symbols.length
    };
    return withRuntimeMetadata({
      kind: 'symbol-library',
      sourceBytes,
      ir,
      metrics
    }, options);
  }

  const ast = parseKicadSchematicCst(rootDocument.root);
  const ir = toSchematicIR(ast);
  const metrics: KicadSchematicRuntimeMetrics = {
    kind: 'schematic',
    sourceBytes,
    sexprNodeCount,
    symbolDefinitionCount: ir.libSymbols.length,
    schematicSymbolInstanceCount: ir.symbols.length,
    connectionNodeCount: countSchematicConnectionNodes(ir)
  };

  return withRuntimeMetadata({
    kind: 'schematic',
    sourceBytes,
    ir,
    metrics
  }, options);
}

/**
 * 统计 KiCad CST 节点数量，供 API/Worker 判断是否需要后台排队或拒绝异常输入。
 */
function countSexprNodes(node: SExprNode): number {
  if (node.kind === 'atom') {
    return 1;
  }

  return 1 + node.items.reduce((total, child) => total + countSexprNodes(child), 0);
}

/**
 * 连接节点度量聚合原理图中会影响网络拓扑的基础元素。
 */
function countSchematicConnectionNodes(ir: KicadSchematicRuntimeDocument['ir']): number {
  return (
    ir.wires.length
    + ir.buses.length
    + ir.busEntries.length
    + ir.junctions.length
    + ir.noConnects.length
    + ir.labels.length
    + ir.globalLabels.length
    + ir.hierarchicalLabels.length
    + ir.sheets.length
  );
}

/**
 * 只在调用方显式传入时携带文件名和执行目标，避免 DTO 出现无意义字段。
 */
function withRuntimeMetadata(
  document: Omit<KicadSymbolLibraryRuntimeDocument, 'fileName' | 'executionTarget'>,
  options: KicadRuntimeParseOptions
): KicadSymbolLibraryRuntimeDocument;
function withRuntimeMetadata(
  document: Omit<KicadSchematicRuntimeDocument, 'fileName' | 'executionTarget'>,
  options: KicadRuntimeParseOptions
): KicadSchematicRuntimeDocument;
function withRuntimeMetadata(
  document:
    | Omit<KicadSymbolLibraryRuntimeDocument, 'fileName' | 'executionTarget'>
    | Omit<KicadSchematicRuntimeDocument, 'fileName' | 'executionTarget'>,
  options: KicadRuntimeParseOptions
): KicadRuntimeDocument {
  return {
    ...document,
    ...(options.fileName === undefined ? {} : { fileName: options.fileName }),
    ...(options.executionTarget === undefined ? {} : { executionTarget: options.executionTarget })
  };
}

/**
 * 使用 UTF-8 字节数而非 JS 字符数匹配上传与后端资源限制语义。
 */
function byteLength(source: string): number {
  return new TextEncoder().encode(source).length;
}
