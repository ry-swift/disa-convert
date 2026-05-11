import { XMLParser, XMLValidator } from 'fast-xml-parser';
import {
  DISA_SYMBOL_PACKAGE_XML_EXTENSION,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_NAMESPACE
} from './symbol-package-format.js';
import {
  collectDisaSymbolPackageDiagnostics,
  type DisaSymbolPackageDiagnostic,
  type DisaSymbolPackageParseResult
} from './symbol-package.js';
import { xmlRootToPackageJson } from './symbol-package-xml-objects.js';
import { isRecord, type XmlChild, type XmlElement } from './symbol-package-xml-types.js';

export {
  DISA_SYMBOL_PACKAGE_XML_EXTENSION,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_NAMESPACE
} from './symbol-package-format.js';

export interface DisaSymbolPackageXmlParseOptions {
  readonly maxInputBytes?: number;
}

export {
  serializeDisaSymbolPackageXml,
  type DisaSymbolPackageXmlSerializeOptions
} from './symbol-package-xml-serializer.js';

const DEFAULT_XML_MAX_INPUT_BYTES = 5 * 1024 * 1024;
const XML_ATTRIBUTE_GROUP_NAME = ':@';
const XML_TEXT_NODE_NAME = '#text';
const XML_ALLOWED_NAMED_ENTITIES = new Set(['amp', 'lt', 'gt', 'quot', 'apos']);

const DISA_XML_PARSER = new XMLParser({
  ignoreAttributes: false,
  attributeNamePrefix: '',
  attributesGroupName: XML_ATTRIBUTE_GROUP_NAME,
  textNodeName: XML_TEXT_NODE_NAME,
  parseTagValue: false,
  parseAttributeValue: false,
  preserveOrder: true,
  processEntities: true,
  removeNSPrefix: false,
  trimValues: true
});

/**
 * 解析 DISA SymbolPackage XML DSYM，并统一落到 canonical 对象池模型。
 *
 * @param source XML DSYM 原文。
 * @param options 输入大小等安全上限。
 * @returns canonical 对象池与诊断；存在 `blocking` 诊断时调用方不应替换当前符号库状态。
 */
export function parseDisaSymbolPackageXml(
  source: string,
  options: DisaSymbolPackageXmlParseOptions = {}
): DisaSymbolPackageParseResult {
  const diagnostics: DisaSymbolPackageDiagnostic[] = [];
  const maxInputBytes = options.maxInputBytes ?? DEFAULT_XML_MAX_INPUT_BYTES;
  if (new TextEncoder().encode(source).byteLength > maxInputBytes) {
    diagnostics.push({
      severity: 'blocking',
      code: 'XML_UNSAFE_CONSTRUCT',
      message: `XML DSYM 超过安全大小上限：${maxInputBytes} bytes`
    });
    return { packageJson: {}, diagnostics };
  }

  if (collectUnsafeXmlConstructDiagnostics(source, diagnostics)) {
    return { packageJson: {}, diagnostics };
  }

  const validation = XMLValidator.validate(source);
  if (validation !== true) {
    pushXmlParseError(diagnostics, formatXmlValidatorError(validation));
    return { packageJson: {}, diagnostics };
  }

  const root = parseXmlTree(source, diagnostics);
  if (!root) {
    return { packageJson: {}, diagnostics };
  }

  if (root.name !== 'root' || root.attributes.xmlns !== DISA_SYMBOL_PACKAGE_XML_NAMESPACE) {
    diagnostics.push({
      severity: 'blocking',
      code: 'XML_NAMESPACE_MISMATCH',
      path: '$',
      message: `XML 根 namespace 必须是 ${DISA_SYMBOL_PACKAGE_XML_NAMESPACE}`
    });
  }

  const packageJson = xmlRootToPackageJson(root, diagnostics);
  return {
    packageJson,
    diagnostics: [...diagnostics, ...collectDisaSymbolPackageDiagnostics(packageJson)]
  };
}

function parseXmlTree(source: string, diagnostics: DisaSymbolPackageDiagnostic[]): XmlElement | undefined {
  const parsed = DISA_XML_PARSER.parse(source) as unknown;
  const roots = fastXmlNodesToChildren(Array.isArray(parsed) ? parsed : [parsed], diagnostics)
    .filter((child): child is XmlElement => typeof child !== 'string');
  if (roots.length !== 1) {
    pushXmlParseError(diagnostics, `XML 必须只有一个根节点，当前为 ${roots.length}`);
    return undefined;
  }
  return roots[0];
}

function fastXmlNodesToChildren(
  nodes: readonly unknown[],
  diagnostics: DisaSymbolPackageDiagnostic[]
): XmlChild[] {
  const children: XmlChild[] = [];
  for (const node of nodes) {
    if (!isRecord(node)) {
      continue;
    }

    const text = node[XML_TEXT_NODE_NAME];
    if (typeof text === 'string' && text.trim().length > 0) {
      children.push(text.trim());
      continue;
    }

    for (const [name, value] of Object.entries(node)) {
      if (name === XML_ATTRIBUTE_GROUP_NAME || name === XML_TEXT_NODE_NAME || name.startsWith('?') || name === '#comment') {
        continue;
      }
      if (!Array.isArray(value)) {
        diagnostics.push({
          severity: 'blocking',
          code: 'XML_PARSE_ERROR',
          path: name,
          message: `XML 节点 ${name} 结构非法`
        });
        continue;
      }
      children.push({
        name,
        attributes: fastXmlAttributes(node[XML_ATTRIBUTE_GROUP_NAME]),
        children: fastXmlNodesToChildren(value, diagnostics)
      });
    }
  }
  return children;
}

function fastXmlAttributes(value: unknown): Readonly<Record<string, string>> {
  if (!isRecord(value)) {
    return {};
  }
  return Object.fromEntries(Object.entries(value).map(([key, item]) => [key, String(item)]));
}

function collectUnsafeXmlConstructDiagnostics(
  source: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): boolean {
  collectProcessingInstructionDiagnostics(source, diagnostics);
  collectDeclarationDiagnostics(source, diagnostics);
  collectUnsupportedNamedEntityDiagnostics(source, diagnostics);
  return diagnostics.some((diagnostic) => diagnostic.severity === 'blocking');
}

function collectProcessingInstructionDiagnostics(
  source: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): void {
  let index = 0;
  let sawXmlDeclaration = false;
  while (index < source.length) {
    const start = source.indexOf('<?', index);
    if (start === -1) {
      return;
    }
    const end = source.indexOf('?>', start + 2);
    if (end === -1) {
      pushUnsafeXml(diagnostics, 'XML processing instruction 未闭合');
      return;
    }

    const instruction = source.slice(start + 2, end).trim();
    const before = source.slice(0, start).trim();
    if (!sawXmlDeclaration && before.length === 0 && /^xml(?:\s|$)/iu.test(instruction)) {
      sawXmlDeclaration = true;
      index = end + 2;
      continue;
    }

    pushUnsafeXml(diagnostics, 'XML 声明之外不允许 processing instruction');
    return;
  }
}

function collectDeclarationDiagnostics(source: string, diagnostics: DisaSymbolPackageDiagnostic[]): void {
  let index = 0;
  while (index < source.length) {
    const start = source.indexOf('<!', index);
    if (start === -1) {
      return;
    }
    if (source.startsWith('<!--', start)) {
      const end = source.indexOf('-->', start + 4);
      if (end === -1) {
        pushXmlParseError(diagnostics, 'XML 注释未闭合');
        return;
      }
      index = end + 3;
      continue;
    }

    pushUnsafeXml(diagnostics, 'XML DSYM 不允许 DTD、ENTITY、CDATA 或其他声明节点');
    return;
  }
}

function collectUnsupportedNamedEntityDiagnostics(source: string, diagnostics: DisaSymbolPackageDiagnostic[]): void {
  for (const match of source.matchAll(/&([A-Za-z_:][\w:.-]*);/gu)) {
    const name = match[1];
    if (name && !XML_ALLOWED_NAMED_ENTITIES.has(name)) {
      pushXmlParseError(diagnostics, `XML 包含未声明命名实体：&${name};`);
      return;
    }
  }
}

function formatXmlValidatorError(validation: Exclude<ReturnType<typeof XMLValidator.validate>, true>): string {
  const error = validation.err;
  const location = error.line !== undefined && error.col !== undefined
    ? `line ${error.line}, col ${error.col}`
    : 'unknown location';
  return `XML 语法非法（${location}）：${error.msg}`;
}

function pushXmlParseError(diagnostics: DisaSymbolPackageDiagnostic[], message: string): void {
  diagnostics.push({
    severity: 'blocking',
    code: 'XML_PARSE_ERROR',
    message
  });
}

function pushUnsafeXml(diagnostics: DisaSymbolPackageDiagnostic[], message: string): void {
  diagnostics.push({
    severity: 'blocking',
    code: 'XML_UNSAFE_CONSTRUCT',
    message
  });
}
