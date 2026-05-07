import { tokenizeSExpr } from './tokenizer.js';
import {
  DEFAULT_SEXPR_PARSE_OPTIONS,
  SExprParseError,
  type SExprAtom,
  type SExprDocument,
  type SExprList,
  type SExprNode,
  type SExprParseOptions
} from './types.js';

// 转换流程第二层：把 token 流组装成 CST。
// CST 保留 atom 的 raw 文本和 source span，后续 KiCad parser 才会解释这些 list 的领域含义。
/**
 * 将 S-expression 文本解析为保留源码信息的 CST 文档。
 *
 * @param input 原始 KiCad S-expression 文本。
 * @param options tokenizer 与嵌套深度限制，避免异常大文件造成资源耗尽。
 * @returns 顶层表达式列表及原始输入文本。
 * @throws SExprParseError 当括号不匹配、嵌套过深或 tokenizer 发现非法输入时抛出。
 */
export function parseSExprDocument(input: string, options: SExprParseOptions = {}): SExprDocument {
  const limits = { ...DEFAULT_SEXPR_PARSE_OPTIONS, ...options };
  const tokens = tokenizeSExpr(input, limits);
  const expressions: SExprNode[] = [];
  const stack: SExprList[] = [];

  for (const token of tokens) {
    if (token.kind === 'open') {
      const list: SExprList = {
        kind: 'list',
        items: [],
        span: { start: token.span.start, end: token.span.end },
        ...(stack.length === 0 ? { sourceText: input } : {})
      };
      appendNode(stack, expressions, list);
      stack.push(list);

      if (stack.length > limits.maxDepth) {
        throw new SExprParseError(`S-expression nesting exceeds ${limits.maxDepth}`, token.span.start);
      }
      continue;
    }

    if (token.kind === 'close') {
      const list = stack.pop();
      if (!list) {
        throw new SExprParseError('Unexpected closing parenthesis', token.span.start);
      }
      list.span = { ...list.span, end: token.span.end };
      continue;
    }

    const atom: SExprAtom = {
      kind: 'atom',
      atomType: token.atomType ?? 'symbol',
      value: token.value ?? token.raw,
      raw: token.raw,
      span: token.span
    };
    appendNode(stack, expressions, atom);
  }

  const unclosed = stack.at(-1);
  if (unclosed) {
    throw new SExprParseError('Unclosed list', unclosed.span.start);
  }

  return {
    expressions,
    source: input
  };
}

/**
 * 把新节点挂到当前栈顶 list；栈为空时表示该节点是顶层表达式。
 */
function appendNode(stack: SExprList[], expressions: SExprNode[], node: SExprNode): void {
  const parent = stack.at(-1);
  if (parent) {
    parent.items.push(node);
    return;
  }
  expressions.push(node);
}
