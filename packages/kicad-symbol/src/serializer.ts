import { printSExprDocument, type SExprList } from '@kicad-interop/sexpr';
import type { KicadSymbolLibrary } from './types.js';

export type KicadSerializeFormat = 'kicad' | 'compact';

export interface KicadSerializeOptions {
  readonly trailingNewline?: boolean;
  readonly format?: KicadSerializeFormat;
  readonly preserveSourceText?: boolean;
}

// 当前阶段的安全回写路径：未编辑的导入文件优先返回解析时保留的原始文本。
// 这样浏览器导出的 `.kicad_sym` 与源文件保持相同行数和排版；后续有真实编辑时，
// 可关闭 `preserveSourceText` 或指定 `format`，再由 S-expression printer 重新排版。
/**
 * 序列化 KiCad 符号库 AST。
 *
 * @param library 已解析或由 IR 回写得到的符号库 AST。
 * @param options 控制原文保留、格式风格和尾随换行策略。
 * @returns KiCad 可打开的 `.kicad_sym` 文本。
 */
export function serializeKicadSymbolLibrary(
  library: KicadSymbolLibrary,
  options: KicadSerializeOptions = {}
): string {
  return serializeKicadSymbolLibraryCst(library.source, options);
}

/**
 * 序列化符号库根 CST；默认优先使用根节点上的 sourceText 实现无损回写。
 */
export function serializeKicadSymbolLibraryCst(root: SExprList, options: KicadSerializeOptions = {}): string {
  const shouldPreserveSourceText = options.preserveSourceText !== false && options.format === undefined;
  if (shouldPreserveSourceText && root.sourceText !== undefined) {
    return applyTrailingNewlinePolicy(root.sourceText, options.trailingNewline ?? true);
  }

  return printSExprDocument(
    { expressions: [root] },
    {
      trailingNewline: options.trailingNewline ?? true,
      style: options.format ?? 'kicad'
    }
  );
}

/**
 * 根据导出选项补齐或移除尾随换行，避免影响 KiCad 文本文件惯例。
 */
function applyTrailingNewlinePolicy(source: string, trailingNewline: boolean): string {
  if (trailingNewline) {
    return source.endsWith('\n') ? source : `${source}\n`;
  }
  return source.replace(/\n+$/, '');
}
