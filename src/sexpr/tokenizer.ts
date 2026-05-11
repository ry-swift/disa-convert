import {
  type SExprAtomType,
  type SExprParseOptions,
  type SourceSpan
} from './types.js';
import {
  atomNodeSpan,
  closeParenSpan,
  openParenSpan,
  parseWithSExprPlus,
  resolveSExprParseLimits,
  type SExprPlusAtomNode,
  type SExprPlusListNode,
  type SExprPlusNode
} from './sexpr-plus-adapter.js';

export type SExprTokenKind = 'open' | 'close' | 'atom';

export interface SExprToken {
  readonly kind: SExprTokenKind;
  readonly atomType?: SExprAtomType;
  readonly value?: string;
  readonly raw: string;
  readonly span: SourceSpan;
}

const NUMBER_PATTERN = /^[+-]?(?:(?:\d+\.\d*)|(?:\d*\.\d+)|(?:\d+))(?:[eE][+-]?\d+)?$/;

// 转换流程第一层：基于 sexpr-plus 的 location 信息生成兼容旧 API 的 token 视图。
// 这一层只处理通用 S-expression 语法和资源上限，不理解 KiCad 的 symbol/pin/graphic 语义。
/**
 * 将原始 S-expression 文本拆分为括号和 atom token。
 *
 * @param input 原始 `.kicad_sym`、`.kicad_sch` 或其他 KiCad S-expression 文本。
 * @param options 资源上限配置，用于限制输入字节数、嵌套深度和 token 数量。
 * @returns 保留原始文本、atom 类型和源码位置的 token 列表。
 * @throws SExprParseError 当输入超过资源上限或字符串转义不完整时抛出。
 */
export function tokenizeSExpr(input: string, options: SExprParseOptions = {}): SExprToken[] {
  const limits = resolveSExprParseLimits(options);
  const tokens: SExprToken[] = [];
  for (const node of parseWithSExprPlus(input, limits)) {
    appendTokens(node, input, tokens);
  }
  return tokens;
}

function appendTokens(node: SExprPlusNode, input: string, tokens: SExprToken[]): void {
  if (node.type === 'list') {
    appendListTokens(node, input, tokens);
    return;
  }
  tokens.push(atomToToken(node, input));
}

function appendListTokens(node: SExprPlusListNode, input: string, tokens: SExprToken[]): void {
  tokens.push({ kind: 'open', raw: '(', span: openParenSpan(node.location) });
  for (const item of node.content) {
    appendTokens(item, input, tokens);
  }
  tokens.push({ kind: 'close', raw: ')', span: closeParenSpan(node.location) });
}

function atomToToken(node: SExprPlusAtomNode, input: string): SExprToken {
  const span = atomNodeSpan(input, node);
  const raw = input.slice(span.start.offset, span.end.offset);
  const atomType: SExprAtomType = node.type === 'string' ? 'string' : NUMBER_PATTERN.test(node.content) ? 'number' : 'symbol';
  return {
    kind: 'atom',
    atomType,
    value: node.content,
    raw,
    span
  };
}
