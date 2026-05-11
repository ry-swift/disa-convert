import sexprPlus = require('sexpr-plus');
import {
  DEFAULT_SEXPR_PARSE_OPTIONS,
  SExprParseError,
  type SExprParseOptions,
  type SourcePosition,
  type SourceSpan
} from './types.js';

export type SExprPlusNode = sexprPlus.Node;
export type SExprPlusListNode = sexprPlus.ListNode;
export type SExprPlusAtomNode = sexprPlus.AtomNode;

export interface SExprParseLimits {
  readonly maxInputBytes: number;
  readonly maxDepth: number;
  readonly maxTokens: number;
}

const TEXT_ENCODER = new TextEncoder();

export function resolveSExprParseLimits(options: SExprParseOptions = {}): SExprParseLimits {
  return { ...DEFAULT_SEXPR_PARSE_OPTIONS, ...options };
}

export function parseWithSExprPlus(input: string, limits: SExprParseLimits): readonly SExprPlusNode[] {
  enforcePreParseLimits(input, limits);
  try {
    return sexprPlus.parse(input);
  } catch (error) {
    throw normalizeParseError(error);
  }
}

export function locationToSpan(location: sexprPlus.Location): SourceSpan {
  return {
    start: clonePosition(location.start),
    end: clonePosition(location.end)
  };
}

export function atomNodeSpan(input: string, node: SExprPlusAtomNode): SourceSpan {
  if (node.type === 'string') {
    return stringLiteralSpan(input, node.location.start);
  }
  return locationToSpan(node.location);
}

export function openParenSpan(location: sexprPlus.Location): SourceSpan {
  const start = clonePosition(location.start);
  return {
    start,
    end: {
      offset: start.offset + 1,
      line: start.line,
      column: start.column + 1
    }
  };
}

export function closeParenSpan(location: sexprPlus.Location): SourceSpan {
  const end = clonePosition(location.end);
  return {
    start: {
      offset: Math.max(0, end.offset - 1),
      line: end.line,
      column: Math.max(1, end.column - 1)
    },
    end
  };
}

function enforcePreParseLimits(input: string, limits: SExprParseLimits): void {
  const byteLength = TEXT_ENCODER.encode(input).byteLength;
  if (byteLength > limits.maxInputBytes) {
    throw new SExprParseError(`S-expression input exceeds ${limits.maxInputBytes} bytes`);
  }

  const state = new PreflightState(input);
  const openLists: SourcePosition[] = [];
  let tokenCount = 0;

  const countToken = (position: SourcePosition): void => {
    tokenCount += 1;
    if (tokenCount > limits.maxTokens) {
      throw new SExprParseError(`S-expression input exceeds ${limits.maxTokens} tokens`, position);
    }
  };

  while (!state.isDone()) {
    state.skipWhitespaceAndComments();
    if (state.isDone()) {
      break;
    }

    const position = state.position();
    const char = state.peek();
    countToken(position);

    if (char === '(') {
      openLists.push(position);
      state.advance();
      if (openLists.length > limits.maxDepth) {
        throw new SExprParseError(`S-expression nesting exceeds ${limits.maxDepth}`, position);
      }
      continue;
    }

    if (char === ')') {
      state.advance();
      if (openLists.pop() === undefined) {
        throw new SExprParseError('Unexpected closing parenthesis', position);
      }
      continue;
    }

    if (char === '"') {
      skipString(state, position);
      continue;
    }

    skipAtom(state);
  }

  const unclosed = openLists.at(-1);
  if (unclosed) {
    throw new SExprParseError('Unclosed list', unclosed);
  }
}

function skipString(state: PreflightState, start: SourcePosition): void {
  state.advance();
  while (!state.isDone()) {
    const char = state.advance();
    if (char === '"') {
      return;
    }

    if (char === '\\') {
      if (state.isDone()) {
        throw new SExprParseError('Unterminated escape sequence in string', state.position());
      }
      state.advance();
    }
  }

  throw new SExprParseError('Unterminated string literal', start);
}

function stringLiteralSpan(input: string, start: SourcePosition): SourceSpan {
  let offset = start.offset;
  let line = start.line;
  let column = start.column;

  const advance = (): string => {
    const char = input[offset];
    if (char === undefined) {
      return '';
    }

    offset += 1;
    if (char === '\n') {
      line += 1;
      column = 1;
    } else {
      column += 1;
    }
    return char;
  };

  advance();
  while (offset < input.length) {
    const char = advance();
    if (char === '"') {
      return {
        start: clonePosition(start),
        end: { offset, line, column }
      };
    }

    if (char === '\\') {
      advance();
    }
  }

  return {
    start: clonePosition(start),
    end: { offset, line, column }
  };
}

function skipAtom(state: PreflightState): void {
  while (!state.isDone()) {
    const char = state.peek();
    if (char === ' ' || char === '\t' || char === '\n' || char === '\r' || char === '(' || char === ')' || char === ';') {
      return;
    }
    state.advance();
  }
}

function normalizeParseError(error: unknown): SExprParseError {
  if (error instanceof SExprParseError) {
    return error;
  }

  const parseError = error as Partial<sexprPlus.ParseError>;
  const position = parseError.location?.start ? clonePosition(parseError.location.start) : undefined;
  return new SExprParseError(error instanceof Error ? error.message : String(error), position);
}

function clonePosition(position: SourcePosition): SourcePosition {
  return {
    offset: position.offset,
    line: position.line,
    column: position.column
  };
}

class PreflightState {
  private offset = 0;
  private line = 1;
  private column = 1;

  constructor(private readonly input: string) {}

  isDone(): boolean {
    return this.offset >= this.input.length;
  }

  peek(): string {
    return this.input[this.offset] ?? '';
  }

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

  position(): SourcePosition {
    return {
      offset: this.offset,
      line: this.line,
      column: this.column
    };
  }

  skipWhitespaceAndComments(): void {
    while (!this.isDone()) {
      const char = this.peek();
      if (char === ' ' || char === '\t' || char === '\n' || char === '\r') {
        this.advance();
        continue;
      }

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
