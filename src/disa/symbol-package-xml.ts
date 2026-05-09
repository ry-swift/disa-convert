import { XMLParser, XMLValidator } from 'fast-xml-parser';
import { create } from 'xmlbuilder2';
import type { SymbolIR } from '../kicad/index.js';
import {
  DISA_SYMBOL_PACKAGE_ROOT_KEYS,
  DISA_SYMBOL_PACKAGE_XML_EXTENSION,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_NAMESPACE
} from './symbol-package-format.js';
import {
  collectDisaSymbolPackageDiagnostics,
  toDisaSymbolPackageJson,
  validateDisaSymbolPackageJson,
  type DisaArc2D,
  type DisaCircle2D,
  type DisaFontAlign,
  type DisaFontDefinition,
  type DisaLineSegment2D,
  type DisaPin,
  type DisaPoint2D,
  type DisaPolycurve2D,
  type DisaRectangle,
  type DisaSymbol,
  type DisaSymbolAttribute,
  type DisaSymbolPackageDiagnostic,
  type DisaSymbolPackageJson,
  type DisaSymbolPackageParseResult,
  type DisaSymbolPackageRootKey,
  type DisaSymbolPackageSerializeOptions,
  type DisaSymbolShape,
  type DisaSymbolSubPart,
  type DisaSymbolText,
  type DisaSymbolTolerance,
  type DisaText2D
} from './symbol-package.js';

export {
  DISA_SYMBOL_PACKAGE_XML_EXTENSION,
  DISA_SYMBOL_PACKAGE_XML_MIME_TYPE,
  DISA_SYMBOL_PACKAGE_XML_NAMESPACE
} from './symbol-package-format.js';

export interface DisaSymbolPackageXmlParseOptions {
  readonly maxInputBytes?: number;
}

export interface DisaSymbolPackageXmlSerializeOptions extends DisaSymbolPackageSerializeOptions {}

interface XmlElement {
  readonly name: string;
  readonly attributes: Readonly<Record<string, string>>;
  readonly children: XmlChild[];
}

type XmlChild = XmlElement | string;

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

type XmlBuilderNode = ReturnType<typeof create>;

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

export function serializeDisaSymbolPackageXml(
  packageJson: DisaSymbolPackageJson,
  options?: DisaSymbolPackageXmlSerializeOptions
): string;
export function serializeDisaSymbolPackageXml(
  symbol: SymbolIR,
  options?: DisaSymbolPackageXmlSerializeOptions
): string;
/**
 * 序列化 DISA SymbolPackage XML DSYM。
 *
 * 输入可以是 canonical 对象池，也可以是 `SymbolIR`。传入 `SymbolIR` 时会先构建
 * canonical DISA 模型，再执行 XML 写出和回读校验，确保 Web 下载内容可重新导入。
 */
export function serializeDisaSymbolPackageXml(
  input: DisaSymbolPackageJson | SymbolIR,
  options: DisaSymbolPackageXmlSerializeOptions = {}
): string {
  const packageJson = isSymbolIR(input) ? toDisaSymbolPackageJson(input, options) : input;
  validateDisaSymbolPackageJson(packageJson);

  const document = create({ version: '1.0' });
  const root = document.ele(DISA_SYMBOL_PACKAGE_XML_NAMESPACE, 'root');
  for (const key of DISA_SYMBOL_PACKAGE_ROOT_KEYS) {
    const items = packageJson[key] ?? [];
    for (const item of items) {
      appendXmlElement(root, key, item);
    }
  }

  const content = root.doc().end({ prettyPrint: true, allowEmptyTags: true });
  const output = options.trailingNewline === false ? content : `${content}\n`;
  const reparsed = parseDisaSymbolPackageXml(output);
  const blocking = reparsed.diagnostics.find((diagnostic) => diagnostic.severity === 'blocking');
  if (blocking) {
    throw new Error(`DISA SymbolPackage XML 回读失败：${blocking.message}`);
  }
  return output;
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

function xmlRootToPackageJson(root: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaSymbolPackageJson {
  const result: Partial<Record<DisaSymbolPackageRootKey, unknown[]>> = {};
  const allowed = new Set<string>(DISA_SYMBOL_PACKAGE_ROOT_KEYS);

  for (const child of elementChildren(root)) {
    if (!allowed.has(child.name)) {
      diagnostics.push({
        severity: 'blocking',
        code: 'UNKNOWN_OBJECT',
        path: `$.${child.name}`,
        message: `XML SymbolPackage 包含未知对象：${child.name}`
      });
      continue;
    }

    const key = child.name as DisaSymbolPackageRootKey;
    const bucket = result[key] ?? [];
    bucket.push(parseRootObject(key, child, diagnostics));
    result[key] = bucket;
  }

  return result as DisaSymbolPackageJson;
}

function parseRootObject(
  key: DisaSymbolPackageRootKey,
  element: XmlElement,
  diagnostics: DisaSymbolPackageDiagnostic[]
): unknown {
  switch (key) {
    case 'LineSegment2D':
      return parseLineSegment2D(element, diagnostics);
    case 'Arc2D':
      return parseArc2D(element, diagnostics);
    case 'Polycurve2D':
      return parsePolycurve2D(element);
    case 'Rectangle':
      return parseRectangle(element, diagnostics);
    case 'Circle2D':
      return parseCircle2D(element, diagnostics);
    case 'FontDefinition':
      return parseFontDefinition(element, diagnostics);
    case 'Text2D':
      return parseText2D(element, diagnostics);
    case 'Symbol':
      return parseSymbol(element, diagnostics);
    case 'SymbolAttribute':
      return parseSymbolAttribute(element, diagnostics);
    case 'SymbolShape':
      return parseSymbolShape(element, diagnostics);
    case 'SymbolText':
      return parseSymbolText(element, diagnostics);
    case 'Pin':
      return parsePin(element, diagnostics);
  }
}

function parseLineSegment2D(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaLineSegment2D {
  return {
    ID: stringField(element, 'ID'),
    EndPoint: pointField(element, 'EndPoint', diagnostics),
    StartPoint: pointField(element, 'StartPoint', diagnostics)
  };
}

function parseArc2D(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaArc2D {
  return {
    ID: stringField(element, 'ID'),
    CenterPoint: pointField(element, 'CenterPoint', diagnostics),
    EndAngle: numberField(element, 'EndAngle', diagnostics),
    Radius: numberField(element, 'Radius', diagnostics),
    StartAngle: numberField(element, 'StartAngle', diagnostics)
  };
}

function parsePolycurve2D(element: XmlElement): DisaPolycurve2D {
  return {
    ID: stringField(element, 'ID'),
    Curve: textChildren(element, 'Curve')
  };
}

function parseRectangle(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaRectangle {
  return {
    ID: stringField(element, 'ID'),
    Height: numberField(element, 'Height', diagnostics),
    Position: pointField(element, 'Position', diagnostics),
    Rotation: numberField(element, 'Rotation', diagnostics),
    Width: numberField(element, 'Width', diagnostics)
  };
}

function parseCircle2D(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaCircle2D {
  return {
    ID: stringField(element, 'ID'),
    CenterPoint: pointField(element, 'CenterPoint', diagnostics),
    Radius: numberField(element, 'Radius', diagnostics)
  };
}

function parseFontDefinition(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaFontDefinition {
  return {
    ID: stringField(element, 'ID'),
    Align: stringField(element, 'Align') as DisaFontAlign,
    CharSpace: numberField(element, 'CharSpace', diagnostics),
    FontFamily: stringField(element, 'FontFamily'),
    Italic: booleanField(element, 'Italic'),
    LineSpace: numberField(element, 'LineSpace', diagnostics),
    Overline: booleanField(element, 'Overline'),
    Strikenout: booleanField(element, 'Strikenout'),
    Underline: booleanField(element, 'Underline'),
    Width: numberField(element, 'Width', diagnostics),
    Weight: numberField(element, 'Weight', diagnostics)
  };
}

function parseText2D(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaText2D {
  return {
    ID: stringField(element, 'ID'),
    FontDefinition: stringField(element, 'FontDefinition'),
    FontSize: numberField(element, 'FontSize', diagnostics),
    Mirror: booleanField(element, 'Mirror'),
    OriginPoint: pointField(element, 'OriginPoint', diagnostics),
    Rotation: numberField(element, 'Rotation', diagnostics),
    Text: stringField(element, 'Text')
  };
}

function parseSymbol(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaSymbol {
  return {
    ID: stringField(element, 'ID'),
    IsHomogeneous: booleanField(element, 'IsHomogeneous'),
    Name: stringField(element, 'Name'),
    Purpose: stringField(element, 'Purpose') as DisaSymbol['Purpose'],
    SubPart: childElements(element, 'SubPart').map((child) => parseSubPart(child)),
    Tolerance: childElements(element, 'Tolerance').map((child) => parseTolerance(child, diagnostics))
  };
}

function parseSubPart(element: XmlElement): DisaSymbolSubPart {
  return {
    Name: stringField(element, 'Name'),
    Shapes: textChildren(element, 'Shapes')
  };
}

function parseTolerance(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaSymbolTolerance {
  return {
    IsZero: booleanField(element, 'IsZero'),
    LimitsValue: numberField(element, 'LimitsValue', diagnostics),
    ToleranceType: stringField(element, 'ToleranceType') as DisaSymbolTolerance['ToleranceType']
  };
}

function parseSymbolAttribute(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaSymbolAttribute {
  return {
    ID: stringField(element, 'ID'),
    Depth: numberField(element, 'Depth', diagnostics),
    FillColor: stringField(element, 'FillColor'),
    Key: stringField(element, 'Key'),
    KeyVisible: booleanField(element, 'KeyVisible'),
    Text: stringField(element, 'Text'),
    Value: stringField(element, 'Value'),
    ValueVisible: booleanField(element, 'ValueVisible')
  };
}

function parseSymbolShape(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaSymbolShape {
  return {
    ID: stringField(element, 'ID'),
    Depth: numberField(element, 'Depth', diagnostics),
    FillColor: stringField(element, 'FillColor'),
    FillLineWidth: numberField(element, 'FillLineWidth', diagnostics),
    FillStyle: stringField(element, 'FillStyle') as DisaSymbolShape['FillStyle'],
    FillVisible: booleanField(element, 'FillVisible'),
    LineColor: stringField(element, 'LineColor'),
    LineStyle: stringField(element, 'LineStyle') as DisaSymbolShape['LineStyle'],
    LineVisible: booleanField(element, 'LineVisible'),
    LineWidth: numberField(element, 'LineWidth', diagnostics),
    Mirror: booleanField(element, 'Mirror'),
    Shape: stringField(element, 'Shape')
  };
}

function parseSymbolText(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaSymbolText {
  return {
    ID: stringField(element, 'ID'),
    Depth: numberField(element, 'Depth', diagnostics),
    FillColor: stringField(element, 'FillColor'),
    Text: stringField(element, 'Text')
  };
}

function parsePin(element: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaPin {
  const pinShape = stringField(element, 'PinShape');
  return {
    ID: stringField(element, 'ID'),
    Attribute: textChildren(element, 'Attribute'),
    Depth: numberField(element, 'Depth', diagnostics),
    ElectricalType: stringField(element, 'ElectricalType') as DisaPin['ElectricalType'],
    Location: pointField(element, 'Location', diagnostics),
    PinColor: stringField(element, 'PinColor'),
    PinLength: numberField(element, 'PinLength', diagnostics),
    PinName: stringField(element, 'PinName'),
    PinNumber: stringField(element, 'PinNumber'),
    ...(pinShape ? { PinShape: pinShape } : {}),
    PinVisible: booleanField(element, 'PinVisible'),
    Rotation: numberField(element, 'Rotation', diagnostics)
  };
}

function pointField(
  element: XmlElement,
  name: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): DisaPoint2D {
  const point = childElement(element, name);
  if (!point) {
    diagnostics.push({
      severity: 'blocking',
      code: 'MISSING_FIELD',
      path: `${element.name}.${name}`,
      message: `${element.name}.${name} 缺失`
    });
    return { X: 0, Y: 0 };
  }
  return {
    X: numberField(point, 'X', diagnostics),
    Y: numberField(point, 'Y', diagnostics)
  };
}

function stringField(element: XmlElement, name: string): string {
  return childElementText(childElement(element, name));
}

function numberField(
  element: XmlElement,
  name: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): number {
  const raw = stringField(element, name);
  const value = Number(raw);
  if (!Number.isFinite(value)) {
    diagnostics.push({
      severity: 'blocking',
      code: 'INVALID_NUMBER',
      path: `${element.name}.${name}`,
      message: `${element.name}.${name} 不是有限数值：${raw || '<empty>'}`
    });
    return 0;
  }
  return value;
}

function booleanField(element: XmlElement, name: string): boolean {
  return stringField(element, name).toLowerCase() === 'true';
}

function textChildren(element: XmlElement, name: string): readonly string[] {
  return childElements(element, name).map((child) => childElementText(child));
}

function childElement(element: XmlElement, name: string): XmlElement | undefined {
  return childElements(element, name)[0];
}

function childElements(element: XmlElement, name: string): readonly XmlElement[] {
  return elementChildren(element).filter((child) => child.name === name);
}

function elementChildren(element: XmlElement): readonly XmlElement[] {
  return element.children.filter((child): child is XmlElement => typeof child !== 'string');
}

function childElementText(element: XmlElement | undefined): string {
  if (!element) {
    return '';
  }
  return element.children
    .filter((child): child is string => typeof child === 'string')
    .join('')
    .trim();
}

function appendXmlElement(parent: XmlBuilderNode, name: string, value: unknown): void {
  const element = parent.ele(name);
  if (!isRecord(value)) {
    element.txt(formatXmlScalar(name, value));
    return;
  }

  for (const key of xmlFieldOrder(name, value)) {
    const child = value[key];
    if (child === undefined) {
      continue;
    }
    if (Array.isArray(child)) {
      for (const item of child) {
        appendXmlElement(element, key, item);
      }
    } else {
      appendXmlElement(element, key, child);
    }
  }
}

function xmlFieldOrder(name: string, value: Record<string, unknown>): readonly string[] {
  switch (name) {
    case 'LineSegment2D':
      return ['ID', 'EndPoint', 'StartPoint'];
    case 'Arc2D':
      return ['ID', 'CenterPoint', 'EndAngle', 'Radius', 'StartAngle'];
    case 'Polycurve2D':
      return ['ID', 'Curve'];
    case 'Rectangle':
      return ['ID', 'Height', 'Position', 'Rotation', 'Width'];
    case 'Circle2D':
      return ['ID', 'CenterPoint', 'Radius'];
    case 'FontDefinition':
      return ['ID', 'Align', 'CharSpace', 'FontFamily', 'Italic', 'LineSpace', 'Overline', 'Strikenout', 'Underline', 'Width', 'Weight'];
    case 'Text2D':
      return ['ID', 'FontDefinition', 'FontSize', 'Mirror', 'OriginPoint', 'Rotation', 'Text'];
    case 'Symbol':
      return ['ID', 'IsHomogeneous', 'Name', 'Purpose', 'SubPart', 'Tolerance'];
    case 'SubPart':
      return ['Name', 'Shapes'];
    case 'Tolerance':
      return ['IsZero', 'LimitsValue', 'ToleranceType'];
    case 'SymbolAttribute':
      return ['ID', 'Depth', 'FillColor', 'Key', 'KeyVisible', 'Text', 'Value', 'ValueVisible'];
    case 'SymbolShape':
      return ['ID', 'Depth', 'FillColor', 'FillLineWidth', 'FillStyle', 'FillVisible', 'LineColor', 'LineStyle', 'LineVisible', 'LineWidth', 'Mirror', 'Shape'];
    case 'SymbolText':
      return ['ID', 'Depth', 'FillColor', 'Text'];
    case 'Pin':
      return ['ID', 'Attribute', 'Depth', 'ElectricalType', 'Location', 'PinColor', 'PinLength', 'PinName', 'PinNumber', 'PinShape', 'PinVisible', 'Rotation'];
    case 'EndPoint':
    case 'StartPoint':
    case 'CenterPoint':
    case 'Position':
    case 'OriginPoint':
    case 'Location':
      return ['X', 'Y'];
    default:
      return Object.keys(value);
  }
}

function formatXmlScalar(name: string, value: unknown): string {
  if (typeof value === 'number') {
    return formatXmlNumber(name, value);
  }
  if (typeof value === 'boolean') {
    return value ? 'true' : 'false';
  }
  return String(value);
}

function formatXmlNumber(name: string, value: number): string {
  if (!Number.isFinite(value)) {
    throw new Error(`DISA SymbolPackage XML 遇到非有限数值：${String(value)}`);
  }
  if (name === 'Rotation' || name === 'StartAngle' || name === 'EndAngle') {
    return trimNumber(value, 12);
  }
  if (name === 'LimitsValue') {
    return String(value);
  }
  return trimNumber(value, 4);
}

function trimNumber(value: number, digits: number): string {
  const rounded = Number(value.toFixed(digits));
  return Object.is(rounded, -0) ? '0' : String(rounded);
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return !!value && typeof value === 'object' && !Array.isArray(value);
}

function isSymbolIR(input: DisaSymbolPackageJson | SymbolIR): input is SymbolIR {
  return 'units' in input && 'name' in input && 'id' in input;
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
