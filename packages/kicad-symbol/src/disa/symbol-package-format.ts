export const DISA_SYMBOL_PACKAGE_JSON_EXTENSION = '.json.dsym';
export const DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE = 'application/json;charset=utf-8';
export const DISA_SYMBOL_PACKAGE_XML_NAMESPACE = 'http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage';
export const DISA_SYMBOL_PACKAGE_XML_EXTENSION = '.xml.dsym';
export const DISA_SYMBOL_PACKAGE_XML_MIME_TYPE = 'application/xml;charset=utf-8';

export const DISA_SYMBOL_PACKAGE_ROOT_KEYS = [
  'LineSegment2D',
  'Arc2D',
  'Polycurve2D',
  'Rectangle',
  'Circle2D',
  'FontDefinition',
  'Text2D',
  'Symbol',
  'SymbolAttribute',
  'SymbolShape',
  'SymbolText',
  'Pin'
] as const;

export type DisaSymbolPackageRootKey = (typeof DISA_SYMBOL_PACKAGE_ROOT_KEYS)[number];
