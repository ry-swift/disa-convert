import {
  SExprParseError,
  type SExprAtom,
  type SExprDocument,
  type SExprList,
  type SExprNode,
  type SExprParseOptions
} from './types.js';
import {
  atomNodeSpan,
  locationToSpan,
  parseWithSExprPlus,
  resolveSExprParseLimits,
  type SExprPlusAtomNode,
  type SExprPlusListNode,
  type SExprPlusNode
} from './sexpr-plus-adapter.js';

const NUMBER_PATTERN = /^[+-]?(?:(?:\d+\.\d*)|(?:\d*\.\d+)|(?:\d+))(?:[eE][+-]?\d+)?$/;

// 转换流程第二层：把 sexpr-plus 的通用语法树投影成项目 CST。
// CST 仍保留 atom 的 raw 文本和 source span，后续 KiCad parser 才会解释这些 list 的领域含义。
/**
 * 将 S-expression 文本解析为保留源码信息的 CST 文档。
 *
 * @param input 原始 KiCad S-expression 文本。
 * @param options tokenizer 与嵌套深度限制，避免异常大文件造成资源耗尽。
 * @returns 顶层表达式列表及原始输入文本。
 * @throws SExprParseError 当括号不匹配、嵌套过深或 tokenizer 发现非法输入时抛出。
 */
export function parseSExprDocument(input: string, options: SExprParseOptions = {}): SExprDocument {
  const limits = resolveSExprParseLimits(options);
  const expressions = parseWithSExprPlus(input, limits)
    .map((node) => convertNode(node, input, 1, limits.maxDepth));

  return {
    expressions,
    source: input
  };
}

function convertNode(node: SExprPlusNode, input: string, depth: number, maxDepth: number): SExprNode {
  if (node.type === 'list') {
    return convertList(node, input, depth, maxDepth);
  }
  return convertAtom(node, input);
}

function convertList(node: SExprPlusListNode, input: string, depth: number, maxDepth: number): SExprList {
  if (depth > maxDepth) {
    throw new SExprParseError(`S-expression nesting exceeds ${maxDepth}`, node.location.start);
  }

  return {
    kind: 'list',
    items: node.content.map((item) => convertNode(item, input, depth + 1, maxDepth)),
    span: locationToSpan(node.location),
    ...(depth === 1 ? { sourceText: input } : {})
  };
}

function convertAtom(node: SExprPlusAtomNode, input: string): SExprAtom {
  const span = atomNodeSpan(input, node);
  const raw = input.slice(span.start.offset, span.end.offset);
  return {
    kind: 'atom',
    atomType: node.type === 'string' ? 'string' : NUMBER_PATTERN.test(node.content) ? 'number' : 'symbol',
    value: node.content,
    raw,
    span
  };
}
