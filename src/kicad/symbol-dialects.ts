export type KicadSymbolLibraryFormatId = 'kicad-symbol-lib' | 'gsch-symbol-lib';

export interface KicadSymbolLibraryDialect {
  readonly formatId: KicadSymbolLibraryFormatId;
  readonly label: string;
  readonly rootToken: 'kicad_symbol_lib' | 'gsch_symbol_lib';
  readonly defaultGenerator: string;
  readonly primaryExtension: string;
  readonly extensions: readonly string[];
  readonly contentType: string;
  readonly serializerStyle: 'kicad' | 'compact';
}

export const KICAD_SYMBOL_LIBRARY_CONTENT_TYPE = 'application/x-kicad-symbol-library;charset=utf-8';
export const GSCH_SYMBOL_LIBRARY_CONTENT_TYPE = 'application/x-gsch-symbol-library;charset=utf-8';

export const KICAD_SYMBOL_LIBRARY_DIALECT: KicadSymbolLibraryDialect = {
  formatId: 'kicad-symbol-lib',
  label: 'KiCad Symbol Library',
  rootToken: 'kicad_symbol_lib',
  defaultGenerator: 'kicad_symbol_editor',
  primaryExtension: '.kicad_sym',
  extensions: ['.kicad_sym'],
  contentType: KICAD_SYMBOL_LIBRARY_CONTENT_TYPE,
  serializerStyle: 'kicad'
};

export const GSCH_SYMBOL_LIBRARY_DIALECT: KicadSymbolLibraryDialect = {
  formatId: 'gsch-symbol-lib',
  label: 'GSch Symbol Library',
  rootToken: 'gsch_symbol_lib',
  defaultGenerator: 'gsch_symbol_editor',
  primaryExtension: '.gsch_symbol_lib',
  extensions: ['.gsch_symbol_lib'],
  contentType: GSCH_SYMBOL_LIBRARY_CONTENT_TYPE,
  serializerStyle: 'compact'
};

export const SYMBOL_LIBRARY_DIALECTS = [
  KICAD_SYMBOL_LIBRARY_DIALECT,
  GSCH_SYMBOL_LIBRARY_DIALECT
] as const satisfies readonly KicadSymbolLibraryDialect[];

/**
 * 按 SDK format id 获取已注册符号库方言。
 */
export function getSymbolLibraryDialect(formatId: KicadSymbolLibraryFormatId): KicadSymbolLibraryDialect | undefined {
  return SYMBOL_LIBRARY_DIALECTS.find((dialect) => dialect.formatId === formatId);
}

/**
 * 按 S-expression root token 获取已注册符号库方言。
 */
export function getSymbolLibraryDialectByRoot(rootToken: string | undefined): KicadSymbolLibraryDialect | undefined {
  return SYMBOL_LIBRARY_DIALECTS.find((dialect) => dialect.rootToken === rootToken);
}

