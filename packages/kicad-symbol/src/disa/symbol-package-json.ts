import { collectDisaSymbolPackageDiagnostics } from './symbol-package-diagnostics.js';
import type {
  DisaSymbolPackageDiagnostic,
  DisaSymbolPackageJson,
  DisaSymbolPackageParseResult
} from './symbol-package-types.js';

const DEFAULT_JSON_MAX_INPUT_BYTES = 5 * 1024 * 1024;

export interface DisaSymbolPackageJsonParseOptions {
  readonly maxInputBytes?: number;
  readonly allowComments?: boolean;
  readonly allowTrailingCommas?: boolean;
}

/**
 * 解析 DISA SymbolPackage JSON DSYM，并容忍部分厂商样例中的 JSONC 注释。
 */
export function parseDisaSymbolPackageJson(
  source: string,
  options: DisaSymbolPackageJsonParseOptions = {}
): DisaSymbolPackageParseResult {
  const diagnostics: DisaSymbolPackageDiagnostic[] = [];
  const maxInputBytes = options.maxInputBytes ?? DEFAULT_JSON_MAX_INPUT_BYTES;
  if (new TextEncoder().encode(source).byteLength > maxInputBytes) {
    diagnostics.push({
      severity: 'blocking',
      code: 'INVALID_JSON',
      message: `JSON DSYM 超过安全大小上限：${maxInputBytes} bytes`
    });
    return { packageJson: {}, diagnostics };
  }

  try {
    const jsonSource = normalizeDisaJsonSource(source, options);
    const packageJson = JSON.parse(jsonSource) as DisaSymbolPackageJson;
    return {
      packageJson,
      diagnostics: [...diagnostics, ...collectDisaSymbolPackageDiagnostics(packageJson)]
    };
  } catch (error) {
    diagnostics.push({
      severity: 'blocking',
      code: 'INVALID_JSON',
      message: `DISA JSON DSYM 解析失败：${error instanceof Error ? error.message : String(error)}`
    });
    return { packageJson: {}, diagnostics };
  }
}

function normalizeDisaJsonSource(
  source: string,
  options: DisaSymbolPackageJsonParseOptions
): string {
  const withoutComments = options.allowComments === false ? source : stripJsonComments(source);
  return options.allowTrailingCommas === false ? withoutComments : stripTrailingCommas(withoutComments);
}

function stripJsonComments(source: string): string {
  let result = '';
  let inString = false;
  let escaped = false;

  for (let index = 0; index < source.length; index += 1) {
    const char = source[index];
    const next = source[index + 1];

    if (inString) {
      result += char;
      if (escaped) {
        escaped = false;
      } else if (char === '\\') {
        escaped = true;
      } else if (char === '"') {
        inString = false;
      }
      continue;
    }

    if (char === '"') {
      inString = true;
      result += char;
      continue;
    }

    if (char === '/' && next === '/') {
      index += 1;
      while (index + 1 < source.length && source[index + 1] !== '\n' && source[index + 1] !== '\r') {
        index += 1;
      }
      continue;
    }

    if (char === '/' && next === '*') {
      index += 1;
      while (index + 1 < source.length) {
        index += 1;
        if (source[index] === '\n' || source[index] === '\r') {
          result += source[index];
        }
        if (source[index] === '*' && source[index + 1] === '/') {
          index += 1;
          break;
        }
      }
      continue;
    }

    result += char;
  }

  return result;
}

function stripTrailingCommas(source: string): string {
  let result = '';
  let inString = false;
  let escaped = false;

  for (let index = 0; index < source.length; index += 1) {
    const char = source[index];

    if (inString) {
      result += char;
      if (escaped) {
        escaped = false;
      } else if (char === '\\') {
        escaped = true;
      } else if (char === '"') {
        inString = false;
      }
      continue;
    }

    if (char === '"') {
      inString = true;
      result += char;
      continue;
    }

    if (char === ',' && isTrailingComma(source, index)) {
      continue;
    }

    result += char;
  }

  return result;
}

function isTrailingComma(source: string, commaIndex: number): boolean {
  for (let index = commaIndex + 1; index < source.length; index += 1) {
    const char = source[index];
    if (char === ' ' || char === '\t' || char === '\n' || char === '\r') {
      continue;
    }
    return char === '}' || char === ']';
  }
  return false;
}
