import type { SExprAtom, SExprDocument, SExprList, SExprNode } from './types.js';

export type SExprPrintStyle = 'compact' | 'kicad';

export interface SExprPrintOptions {
  readonly indent?: string;
  readonly trailingNewline?: boolean;
  readonly maxInlineAtoms?: number;
  readonly style?: SExprPrintStyle;
}

const DEFAULT_PRINT_OPTIONS = {
  indent: '\t',
  trailingNewline: true,
  maxInlineAtoms: 4,
  style: 'compact'
} as const satisfies Required<SExprPrintOptions>;

// 转换流程的回写出口：把 CST/AST 中保留的 S-expression 节点重新打印成 KiCad 可读文本。
// 它只负责格式化和字符串转义，不判断 symbol/pin 等 KiCad 语义是否合法。
/**
 * 将 S-expression 文档打印为 KiCad 可读取的文本。
 *
 * @param document 由 parser 产出的 CST 文档或等价结构。
 * @param options 缩进、尾随换行和打印风格配置。
 * @returns 已完成字符串转义和列表格式化的 S-expression 文本。
 */
export function printSExprDocument(document: SExprDocument, options: SExprPrintOptions = {}): string {
  const resolved = { ...DEFAULT_PRINT_OPTIONS, ...options };
  const body = document.expressions.map((node) => printSExpr(node, resolved)).join('\n');
  return resolved.trailingNewline ? `${body}\n` : body;
}

/**
 * 打印单个 S-expression 节点，适用于测试或局部回写场景。
 */
export function printSExpr(node: SExprNode, options: SExprPrintOptions = {}): string {
  return printNode(node, { ...DEFAULT_PRINT_OPTIONS, ...options }, 0);
}

/**
 * 按节点类型分派 atom 与 list 打印逻辑。
 */
function printNode(node: SExprNode, options: Required<SExprPrintOptions>, depth: number): string {
  if (node.kind === 'atom') {
    return printAtom(node);
  }
  return printList(node, options, depth);
}

/**
 * 使用通用紧凑策略打印列表，较短的纯 atom 列表会保持单行。
 */
function printList(list: SExprList, options: Required<SExprPrintOptions>, depth: number): string {
  if (list.items.length === 0) {
    return '()';
  }

  if (options.style === 'kicad') {
    return printKicadList(list, options, depth);
  }

  const inline = list.items.every((item) => item.kind === 'atom') && list.items.length <= options.maxInlineAtoms;
  if (inline) {
    return `(${list.items.map((item) => printNode(item, options, depth)).join(' ')})`;
  }

  const [head, ...rest] = list.items;
  const currentIndent = options.indent.repeat(depth);
  const childIndent = options.indent.repeat(depth + 1);
  const headText = head ? printNode(head, options, depth + 1) : '';
  const children = rest.map((item) => `${childIndent}${printNode(item, options, depth + 1)}`).join('\n');

  if (children.length === 0) {
    return `(${headText})`;
  }

  return `(${headText}\n${children}\n${currentIndent})`;
}

/**
 * 使用接近 KiCad 输出习惯的列表布局打印，避免大型子列表被过度内联。
 */
function printKicadList(list: SExprList, options: Required<SExprPrintOptions>, depth: number): string {
  if (list.items.every((item) => item.kind === 'atom')) {
    return `(${list.items.map((item) => printNode(item, options, depth)).join(' ')})`;
  }

  const [head, ...rest] = list.items;
  const currentIndent = options.indent.repeat(depth);
  const childIndent = options.indent.repeat(depth + 1);
  const headText = head ? printNode(head, options, depth + 1) : '';
  const children = rest.map((item) => `${childIndent}${printNode(item, options, depth + 1)}`).join('\n');

  if (children.length === 0) {
    return `(${headText})`;
  }

  return `(${headText}\n${children}\n${currentIndent})`;
}

/**
 * 打印 atom；字符串 atom 始终重新转义，其他 atom 优先复用 raw 以保留原始数值格式。
 */
function printAtom(atom: SExprAtom): string {
  if (atom.atomType === 'string') {
    return `"${escapeSExprString(atom.value)}"`;
  }
  return atom.raw || atom.value;
}

/**
 * 转义 S-expression 字符串字面量中的反斜杠、引号和控制换行字符。
 */
function escapeSExprString(value: string): string {
  return value
    .replaceAll('\\', '\\\\')
    .replaceAll('"', '\\"')
    .replaceAll('\n', '\\n')
    .replaceAll('\r', '\\r')
    .replaceAll('\t', '\\t');
}
