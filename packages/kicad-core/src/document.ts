import { parseSExprDocument, SExprParseError, type SExprList, type SExprParseOptions } from '@kicad-interop/sexpr';
import { isList, listHead } from './cst-utils.js';

export type KicadDocumentKind = 'symbol-library' | 'schematic';
type KicadDocumentSymbolLibraryFormatId = 'kicad-symbol-lib' | 'gsch-symbol-lib';
export type KicadDocumentFormatId = KicadDocumentSymbolLibraryFormatId | 'kicad-schematic';

export interface KicadDocumentRoot {
  readonly kind: KicadDocumentKind;
  readonly formatId: KicadDocumentFormatId;
  readonly rootToken: string;
  readonly root: SExprList;
  readonly source: string;
}

// KiCad 文件级入口只负责根节点种类识别；具体业务字段由 symbol/schematic parser 分层处理。
/**
 * 解析 KiCad 文档根节点并识别文件类型。
 *
 * @param input `.kicad_sym` 或 `.kicad_sch` 的原始 S-expression 文本。
 * @returns 根列表、原始文本和文档类型；具体字段解析留给对应 parser。
 * @throws SExprParseError 当文档没有唯一根列表或根节点类型不受支持时抛出。
 */
export function parseKicadDocumentRoot(input: string, options: SExprParseOptions = {}): KicadDocumentRoot {
  const document = parseSExprDocument(input, options);
  const expression = document.expressions[0];
  if (document.expressions.length !== 1 || !isList(expression)) {
    throw new SExprParseError('KiCad document must contain one root list');
  }

  const head = listHead(expression);
  const symbolDialect = symbolLibraryRootDialect(head);
  if (symbolDialect) {
    return {
      kind: 'symbol-library',
      formatId: symbolDialect.formatId,
      rootToken: symbolDialect.rootToken,
      root: expression,
      source: input
    };
  }

  switch (head) {
    case 'kicad_sch':
      return { kind: 'schematic', formatId: 'kicad-schematic', rootToken: 'kicad_sch', root: expression, source: input };
    default:
      throw new SExprParseError(`Unsupported KiCad document root ${head ?? '<unknown>'}`, expression.span.start);
  }
}

function symbolLibraryRootDialect(rootToken: string | undefined): {
  readonly formatId: KicadDocumentSymbolLibraryFormatId;
  readonly rootToken: 'kicad_symbol_lib' | 'gsch_symbol_lib';
} | undefined {
  switch (rootToken) {
    case 'kicad_symbol_lib':
      return { formatId: 'kicad-symbol-lib', rootToken };
    case 'gsch_symbol_lib':
      return { formatId: 'gsch-symbol-lib', rootToken };
    default:
      return undefined;
  }
}
