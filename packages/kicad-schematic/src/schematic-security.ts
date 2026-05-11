import {
  DEFAULT_SEXPR_PARSE_OPTIONS,
  SExprParseError,
  type SExprParseOptions,
  type SourcePosition
} from '@kicad-interop/sexpr';
import { parseKicadSchematic } from './schematic-parser.js';
import type { KicadSchematic } from './schematic-types.js';

export type SchematicSecurityDiagnosticSeverity = 'error' | 'warning';

export type SchematicSecurityDiagnosticCode =
  | 'source-too-large'
  | 'nesting-too-deep'
  | 'token-limit-exceeded'
  | 'parse-error'
  | 'unsafe-url';

export interface SchematicSecurityDiagnostic {
  readonly severity: SchematicSecurityDiagnosticSeverity;
  readonly code: SchematicSecurityDiagnosticCode;
  readonly message: string;
  readonly position?: SourcePosition;
  readonly details?: Record<string, unknown>;
}

export interface SchematicSafeParseOptions extends SExprParseOptions {
  readonly maxSourceBytes?: number;
}

export interface SchematicSafeParseSuccess {
  readonly ok: true;
  readonly schematic: KicadSchematic;
  readonly diagnostics: readonly SchematicSecurityDiagnostic[];
}

export interface SchematicSafeParseFailure {
  readonly ok: false;
  readonly diagnostics: readonly SchematicSecurityDiagnostic[];
}

export type SchematicSafeParseResult = SchematicSafeParseSuccess | SchematicSafeParseFailure;

export interface SchematicUrlValidationResult {
  readonly ok: boolean;
  readonly sanitized?: string;
  readonly diagnostic?: SchematicSecurityDiagnostic;
}

export const DEFAULT_KICAD_SCHEMATIC_SAFETY_LIMITS = {
  ...DEFAULT_SEXPR_PARSE_OPTIONS
} as const satisfies Required<SExprParseOptions>;

const SAFE_URL_PROTOCOLS = new Set(['http:', 'https:', 'mailto:']);

/**
 * 安全解析外部 `.kicad_sch` 文本，返回稳定诊断而不是把底层异常泄漏给上层 UI/API。
 *
 * 这里仍复用 KiCad S-expression CST parser；安全包装只负责资源上限、异常归类和诊断结构化，
 * 不创建第二套 schematic 语义解析器，避免和无损 round-trip 路径分叉。
 */
export function parseKicadSchematicSafely(
  source: string,
  options: SchematicSafeParseOptions = {}
): SchematicSafeParseResult {
  const limits = normalizeSchematicSafetyLimits(options);
  const sourceBytes = byteLength(source);

  if (sourceBytes > limits.maxInputBytes) {
    return {
      ok: false,
      diagnostics: [createDiagnostic(
        'source-too-large',
        `Schematic input exceeds ${limits.maxInputBytes} bytes.`,
        {
          sourceBytes,
          maxInputBytes: limits.maxInputBytes
        }
      )]
    };
  }

  try {
    return {
      ok: true,
      schematic: parseKicadSchematic(source, limits),
      diagnostics: []
    };
  } catch (error) {
    return {
      ok: false,
      diagnostics: [diagnosticFromParseError(error)]
    };
  }
}

/**
 * 校验可能被 Web 层渲染为链接的 schematic 字符串。
 *
 * AST/IR 中的原始字符串保持无损；只有导出或 UI 投影准备生成 URL 属性时才使用此函数。
 */
export function validateSchematicUrl(value: string): SchematicUrlValidationResult {
  const sanitized = sanitizeSchematicUrl(value);
  if (sanitized !== undefined) {
    return { ok: true, sanitized };
  }

  return {
    ok: false,
    diagnostic: createDiagnostic('unsafe-url', 'Schematic URL uses an unsafe or unsupported protocol.', {
      value
    })
  };
}

/**
 * 返回可安全进入 Web URL 属性的值；不安全时返回 undefined 让调用方丢弃该属性。
 */
export function sanitizeSchematicUrl(value: string): string | undefined {
  const trimmed = value.trim();
  if (trimmed.length === 0 || trimmed.startsWith('//')) {
    return undefined;
  }

  const protocolMatch = /^[a-zA-Z][a-zA-Z0-9+.-]*:/u.exec(trimmed);
  if (!protocolMatch) {
    return trimmed;
  }

  return SAFE_URL_PROTOCOLS.has(protocolMatch[0].toLowerCase()) ? trimmed : undefined;
}

function normalizeSchematicSafetyLimits(options: SchematicSafeParseOptions): Required<SExprParseOptions> {
  const maxInputBytes = options.maxInputBytes
    ?? options.maxSourceBytes
    ?? DEFAULT_KICAD_SCHEMATIC_SAFETY_LIMITS.maxInputBytes;

  return {
    maxInputBytes,
    maxDepth: options.maxDepth ?? DEFAULT_KICAD_SCHEMATIC_SAFETY_LIMITS.maxDepth,
    maxTokens: options.maxTokens ?? DEFAULT_KICAD_SCHEMATIC_SAFETY_LIMITS.maxTokens
  };
}

function diagnosticFromParseError(error: unknown): SchematicSecurityDiagnostic {
  const message = error instanceof Error ? error.message : String(error);
  const position = error instanceof SExprParseError ? error.position : undefined;

  if (message.includes('nesting exceeds')) {
    return createDiagnostic('nesting-too-deep', message, undefined, position);
  }

  if (message.includes('tokens')) {
    return createDiagnostic('token-limit-exceeded', message, undefined, position);
  }

  if (message.includes('input exceeds') && message.includes('bytes')) {
    return createDiagnostic('source-too-large', message, undefined, position);
  }

  return createDiagnostic('parse-error', message, undefined, position);
}

function createDiagnostic(
  code: SchematicSecurityDiagnosticCode,
  message: string,
  details?: Record<string, unknown>,
  position?: SourcePosition
): SchematicSecurityDiagnostic {
  return {
    severity: 'error',
    code,
    message,
    ...(position === undefined ? {} : { position }),
    ...(details === undefined ? {} : { details })
  };
}

function byteLength(source: string): number {
  return new TextEncoder().encode(source).length;
}
