import { printSExprDocument, type SExprList } from '@kicad-interop/sexpr';
import type { KicadSchematic } from './schematic-types.js';

export type KicadSchematicSerializeFormat = 'kicad' | 'compact';

export interface KicadSchematicSerializeOptions {
  readonly trailingNewline?: boolean;
  readonly format?: KicadSchematicSerializeFormat;
  readonly preserveSourceText?: boolean;
}

// Phase 9 只承诺未编辑 schematic 的安全回写：默认返回导入时保留的原始文本。
// 后续编辑物化属于 Phase 11，当前显式格式化只通过 CST printer 重新排版。
/**
 * 序列化 KiCad schematic AST。
 *
 * @param schematic 已解析的 `.kicad_sch` AST。
 * @param options 控制原文保留、格式风格和尾随换行策略。
 * @returns KiCad 可读取的 schematic 文本。
 */
export function serializeKicadSchematic(
  schematic: KicadSchematic,
  options: KicadSchematicSerializeOptions = {}
): string {
  return serializeKicadSchematicCst(schematic.source, options);
}

/**
 * 序列化 schematic 根 CST；默认保留导入时的 sourceText 以支持未编辑文件无损回写。
 */
export function serializeKicadSchematicCst(
  root: SExprList,
  options: KicadSchematicSerializeOptions = {}
): string {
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
 * 按调用方策略补齐或剥离文件尾部换行。
 */
function applyTrailingNewlinePolicy(source: string, trailingNewline: boolean): string {
  if (trailingNewline) {
    return source.endsWith('\n') ? source : `${source}\n`;
  }
  return source.replace(/\n+$/, '');
}
