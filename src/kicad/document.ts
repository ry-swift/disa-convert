import { parseSExprDocument, SExprParseError, type SExprList } from '../sexpr/index.js';
import { isList, listHead } from './cst-utils.js';

export type KicadDocumentKind = 'symbol-library' | 'schematic';

export interface KicadDocumentRoot {
  readonly kind: KicadDocumentKind;
  readonly root: SExprList;
  readonly source: string;
}

// KiCad 文件级入口只负责根节点种类识别；具体业务字段由 symbol/schematic parser 分层处理。
export function parseKicadDocumentRoot(input: string): KicadDocumentRoot {
  const document = parseSExprDocument(input);
  const expression = document.expressions[0];
  if (document.expressions.length !== 1 || !isList(expression)) {
    throw new SExprParseError('KiCad document must contain one root list');
  }

  const head = listHead(expression);
  switch (head) {
    case 'kicad_symbol_lib':
      return { kind: 'symbol-library', root: expression, source: input };
    case 'kicad_sch':
      return { kind: 'schematic', root: expression, source: input };
    default:
      throw new SExprParseError(`Unsupported KiCad document root ${head ?? '<unknown>'}`, expression.span.start);
  }
}
