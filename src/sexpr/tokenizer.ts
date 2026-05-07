import {
  DEFAULT_SEXPR_PARSE_OPTIONS,
  SExprParseError,
  type SExprAtomType,
  type SExprParseOptions,
  type SourcePosition,
  type SourceSpan
} from './types.js';

export type SExprTokenKind = 'open' | 'close' | 'atom';

export interface SExprToken {
  readonly kind: SExprTokenKind;
  readonly atomType?: SExprAtomType;
  readonly value?: string;
  readonly raw: string;
  readonly span: SourceSpan;
}

const NUMBER_PATTERN = /^[+-]?(?:(?:\d+\.\d*)|(?:\d*\.\d+)|(?:\d+))(?:[eE][+-]?\d+)?$/;

// 转换流程第一层：把原始 `.kicad_sym` 文本拆成括号和 atom token。
// 这一层只处理通用 S-expression 语法、转义和资源上限，不理解 KiCad 的 symbol/pin/graphic 语义。
/**
 * 将原始 S-expression 文本拆分为括号和 atom token。
 *
 * @param input 原始 `.kicad_sym`、`.kicad_sch` 或其他 KiCad S-expression 文本。
 * @param options 资源上限配置，用于限制输入字节数、嵌套深度和 token 数量。
 * @returns 保留原始文本、atom 类型和源码位置的 token 列表。
 * @throws SExprParseError 当输入超过资源上限或字符串转义不完整时抛出。
 */
export function tokenizeSExpr(input: string, options: SExprParseOptions = {}): SExprToken[] {
  const limits = { ...DEFAULT_SEXPR_PARSE_OPTIONS, ...options };
  const byteLength = new TextEncoder().encode(input).length;
  if (byteLength > limits.maxInputBytes) {
    throw new SExprParseError(`S-expression input exceeds ${limits.maxInputBytes} bytes`);
  }

  const state = new TokenizerState(input);
  const tokens: SExprToken[] = [];

  while (!state.isDone()) {
    state.skipWhitespaceAndComments();
    if (state.isDone()) {
      break;
    }

    const token = readToken(state);
    tokens.push(token);
    if (tokens.length > limits.maxTokens) {
      throw new SExprParseError(`S-expression input exceeds ${limits.maxTokens} tokens`, token.span.start);
    }
  }

  return tokens;
}

/**
 * 读取当前位置的单个 token，并将括号、字符串和裸 atom 分派到各自解析路径。
 */
function readToken(state: TokenizerState): SExprToken {
  const start = state.position();
  const char = state.peek();

  if (char === '(') {
    state.advance();
    return { kind: 'open', raw: '(', span: { start, end: state.position() } };
  }

  if (char === ')') {
    state.advance();
    return { kind: 'close', raw: ')', span: { start, end: state.position() } };
  }

  if (char === '"') {
    return readStringToken(state);
  }

  return readBareAtomToken(state);
}

/**
 * 读取双引号字符串 atom，保留 raw 文本并把受支持的转义还原为语义值。
 */
function readStringToken(state: TokenizerState): SExprToken {
  const start = state.position();
  let raw = state.advance();
  let value = '';

  while (!state.isDone()) {
    const char = state.advance();
    raw += char;

    if (char === '"') {
      return {
        kind: 'atom',
        atomType: 'string',
        value,
        raw,
        span: { start, end: state.position() }
      };
    }

    if (char === '\\') {
      if (state.isDone()) {
        throw new SExprParseError('Unterminated escape sequence in string', state.position());
      }
      const escaped = state.advance();
      raw += escaped;
      value += unescapeChar(escaped);
      continue;
    }

    value += char;
  }

  throw new SExprParseError('Unterminated string literal', start);
}

/**
 * 读取非字符串 atom，并用 KiCad 兼容的数值模式区分 number 与 symbol。
 */
function readBareAtomToken(state: TokenizerState): SExprToken {
  const start = state.position();
  let raw = '';

  while (!state.isDone()) {
    const char = state.peek();
    if (isWhitespace(char) || char === '(' || char === ')') {
      break;
    }
    raw += state.advance();
  }

  if (raw.length === 0) {
    throw new SExprParseError(`Unexpected character "${state.peek()}"`, start);
  }

  return {
    kind: 'atom',
    atomType: NUMBER_PATTERN.test(raw) ? 'number' : 'symbol',
    value: raw,
    raw,
    span: { start, end: state.position() }
  };
}

/**
 * 还原字符串字面量中的基础转义；未知转义按原字符保留以避免误丢 KiCad 数据。
 */
function unescapeChar(char: string): string {
  switch (char) {
    case 'n':
      return '\n';
    case 'r':
      return '\r';
    case 't':
      return '\t';
    case '"':
      return '"';
    case '\\':
      return '\\';
    default:
      return char;
  }
}

/**
 * 判断通用 S-expression 空白字符，注释处理由状态机单独完成。
 */
function isWhitespace(char: string): boolean {
  return char === ' ' || char === '\t' || char === '\n' || char === '\r';
}

class TokenizerState {
  private offset = 0;
  private line = 1;
  private column = 1;

  /**
   * 创建 tokenizer 游标状态，后续所有位置都按源码 offset、行、列同步推进。
   */
  constructor(private readonly input: string) {}

  /**
   * 判断游标是否已越过输入末尾。
   */
  isDone(): boolean {
    return this.offset >= this.input.length;
  }

  /**
   * 查看当前字符但不移动游标；到达末尾时返回空字符串。
   */
  peek(): string {
    return this.input[this.offset] ?? '';
  }

  /**
   * 消费当前字符并更新 offset、行号和列号。
   */
  advance(): string {
    const char = this.input[this.offset];
    if (char === undefined) {
      return '';
    }

    this.offset += 1;
    if (char === '\n') {
      this.line += 1;
      this.column = 1;
    } else {
      this.column += 1;
    }
    return char;
  }

  /**
   * 返回当前游标位置，用于 token span 和错误诊断。
   */
  position(): SourcePosition {
    return {
      offset: this.offset,
      line: this.line,
      column: this.column
    };
  }

  /**
   * 跳过空白和分号注释，确保注释不会进入后续 KiCad CST 语义层。
   */
  skipWhitespaceAndComments(): void {
    while (!this.isDone()) {
      const char = this.peek();
      if (isWhitespace(char)) {
        this.advance();
        continue;
      }

      // KiCad 输出通常不带注释；这里兼容常见 S-expression 分号注释，
      // 注释不会进入 CST，避免后续 KiCad 语义层误把注释当节点。
      if (char === ';') {
        while (!this.isDone() && this.peek() !== '\n') {
          this.advance();
        }
        continue;
      }

      break;
    }
  }
}
