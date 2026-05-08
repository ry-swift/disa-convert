import type { SymbolIR } from '../kicad/index.js';
import {
  collectDisaSymbolPackageDiagnostics,
  DISA_SYMBOL_PACKAGE_ROOT_KEYS,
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

export const DISA_SYMBOL_PACKAGE_XML_NAMESPACE = 'http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage';
export const DISA_SYMBOL_PACKAGE_XML_EXTENSION = '.xml.dsym';
export const DISA_SYMBOL_PACKAGE_XML_MIME_TYPE = 'application/xml;charset=utf-8';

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

  const lines = ['<?xml version="1.0"?>', `<root xmlns="${DISA_SYMBOL_PACKAGE_XML_NAMESPACE}">`];
  for (const key of DISA_SYMBOL_PACKAGE_ROOT_KEYS) {
    const items = packageJson[key] ?? [];
    for (const item of items) {
      lines.push(...serializeXmlElement(key, item, 1));
    }
  }
  lines.push('</root>');

  const content = lines.join('\n');
  const output = options.trailingNewline === false ? content : `${content}\n`;
  const reparsed = parseDisaSymbolPackageXml(output);
  const blocking = reparsed.diagnostics.find((diagnostic) => diagnostic.severity === 'blocking');
  if (blocking) {
    throw new Error(`DISA SymbolPackage XML 回读失败：${blocking.message}`);
  }
  return output;
}

function parseXmlTree(source: string, diagnostics: DisaSymbolPackageDiagnostic[]): XmlElement | undefined {
  const stack: XmlElement[] = [];
  const roots: XmlElement[] = [];
  let index = 0;
  let sawRoot = false;

  while (index < source.length) {
    if (source.startsWith('<!--', index)) {
      const end = source.indexOf('-->', index + 4);
      if (end === -1) {
        pushXmlParseError(diagnostics, 'XML 注释未闭合');
        return undefined;
      }
      index = end + 3;
      continue;
    }

    if (source.startsWith('<?', index)) {
      const end = source.indexOf('?>', index + 2);
      if (end === -1) {
        pushUnsafeXml(diagnostics, 'XML processing instruction 未闭合');
        return undefined;
      }
      const instruction = source.slice(index + 2, end).trim();
      const before = source.slice(0, index).trim();
      if (!/^xml(?:\s|$)/iu.test(instruction) || before.length > 0 || sawRoot) {
        pushUnsafeXml(diagnostics, 'XML 声明之外不允许 processing instruction');
        return undefined;
      }
      index = end + 2;
      continue;
    }

    if (source.startsWith('<!', index)) {
      pushUnsafeXml(diagnostics, 'XML DSYM 不允许 DTD、ENTITY 或其他声明节点');
      return undefined;
    }

    if (source.startsWith('</', index)) {
      const end = source.indexOf('>', index + 2);
      if (end === -1) {
        pushXmlParseError(diagnostics, 'XML 结束标签未闭合');
        return undefined;
      }
      const name = source.slice(index + 2, end).trim();
      const current = stack.pop();
      if (!current || current.name !== name) {
        pushXmlParseError(diagnostics, `XML 标签闭合不匹配：${name}`);
        return undefined;
      }
      index = end + 1;
      continue;
    }

    if (source.startsWith('<', index)) {
      const end = findTagEnd(source, index + 1);
      if (end === -1) {
        pushXmlParseError(diagnostics, 'XML 起始标签未闭合');
        return undefined;
      }
      const rawTag = source.slice(index + 1, end).trim();
      const selfClosing = rawTag.endsWith('/');
      const element = parseStartTag(selfClosing ? rawTag.slice(0, -1).trim() : rawTag, diagnostics);
      if (!element) {
        return undefined;
      }

      const parent = stack[stack.length - 1];
      if (parent) {
        parent.children.push(element);
      } else {
        roots.push(element);
        sawRoot = true;
      }
      if (!selfClosing) {
        stack.push(element);
      }
      index = end + 1;
      continue;
    }

    const nextTag = source.indexOf('<', index);
    const end = nextTag === -1 ? source.length : nextTag;
    const text = source.slice(index, end);
    if (text.trim().length > 0) {
      const parent = stack[stack.length - 1];
      if (!parent) {
        pushXmlParseError(diagnostics, 'XML 根节点之外存在数据文本');
        return undefined;
      }
      parent.children.push(decodeXmlText(text.trim(), diagnostics));
    }
    index = end;
  }

  if (stack.length > 0) {
    pushXmlParseError(diagnostics, `XML 标签未闭合：${stack.at(-1)?.name ?? 'unknown'}`);
    return undefined;
  }
  if (roots.length !== 1) {
    pushXmlParseError(diagnostics, `XML 必须只有一个根节点，当前为 ${roots.length}`);
    return undefined;
  }
  return roots[0];
}

function parseStartTag(rawTag: string, diagnostics: DisaSymbolPackageDiagnostic[]): XmlElement | undefined {
  const nameMatch = rawTag.match(/^([A-Za-z_][\w:.-]*)(.*)$/u);
  if (!nameMatch) {
    pushXmlParseError(diagnostics, `XML 起始标签非法：${rawTag}`);
    return undefined;
  }

  return {
    name: nameMatch[1]!,
    attributes: parseAttributes(nameMatch[2] ?? '', diagnostics),
    children: []
  };
}

function parseAttributes(raw: string, diagnostics: DisaSymbolPackageDiagnostic[]): Readonly<Record<string, string>> {
  const attributes: Record<string, string> = {};
  let index = 0;
  while (index < raw.length) {
    while (/\s/u.test(raw[index] ?? '')) {
      index += 1;
    }
    if (index >= raw.length) {
      break;
    }

    const nameMatch = raw.slice(index).match(/^([A-Za-z_][\w:.-]*)\s*=\s*/u);
    if (!nameMatch) {
      pushXmlParseError(diagnostics, `XML 属性语法非法：${raw.slice(index)}`);
      return attributes;
    }
    const name = nameMatch[1]!;
    index += nameMatch[0].length;
    const quote = raw[index];
    if (quote !== '"' && quote !== "'") {
      pushXmlParseError(diagnostics, `XML 属性 ${name} 必须使用引号`);
      return attributes;
    }
    index += 1;
    const end = raw.indexOf(quote, index);
    if (end === -1) {
      pushXmlParseError(diagnostics, `XML 属性 ${name} 未闭合`);
      return attributes;
    }
    attributes[name] = decodeXmlText(raw.slice(index, end), diagnostics);
    index = end + 1;
  }
  return attributes;
}

function findTagEnd(source: string, start: number): number {
  let quote: string | undefined;
  for (let index = start; index < source.length; index += 1) {
    const char = source[index];
    if (quote) {
      if (char === quote) {
        quote = undefined;
      }
      continue;
    }
    if (char === '"' || char === "'") {
      quote = char;
      continue;
    }
    if (char === '>') {
      return index;
    }
  }
  return -1;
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

function serializeXmlElement(name: string, value: unknown, depth: number): string[] {
  const indent = '  '.repeat(depth);
  if (!isRecord(value)) {
    return [`${indent}<${name}>${escapeXmlText(formatXmlScalar(name, value))}</${name}>`];
  }

  const lines = [`${indent}<${name}>`];
  for (const key of xmlFieldOrder(name, value)) {
    const child = value[key];
    if (child === undefined) {
      continue;
    }
    if (Array.isArray(child)) {
      for (const item of child) {
        lines.push(...serializeXmlElement(key, item, depth + 1));
      }
    } else {
      lines.push(...serializeXmlElement(key, child, depth + 1));
    }
  }
  lines.push(`${indent}</${name}>`);
  return lines;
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

function decodeXmlText(value: string, diagnostics: DisaSymbolPackageDiagnostic[]): string {
  return value.replace(/&(#x[0-9a-f]+|#\d+|amp|lt|gt|quot|apos);/giu, (entity, body: string) => {
    switch (body) {
      case 'amp':
        return '&';
      case 'lt':
        return '<';
      case 'gt':
        return '>';
      case 'quot':
        return '"';
      case 'apos':
        return "'";
      default:
        if (body.startsWith('#x')) {
          return decodeCodePoint(Number.parseInt(body.slice(2), 16), entity, diagnostics);
        }
        if (body.startsWith('#')) {
          return decodeCodePoint(Number.parseInt(body.slice(1), 10), entity, diagnostics);
        }
        return entity;
    }
  });
}

function decodeCodePoint(
  codePoint: number,
  entity: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): string {
  if (!Number.isInteger(codePoint) || codePoint < 0) {
    pushXmlParseError(diagnostics, `XML 字符实体非法：${entity}`);
    return '';
  }
  return String.fromCodePoint(codePoint);
}

function escapeXmlText(value: string): string {
  return value
    .replace(/&/gu, '&amp;')
    .replace(/</gu, '&lt;')
    .replace(/>/gu, '&gt;')
    .replace(/"/gu, '&quot;')
    .replace(/'/gu, '&apos;');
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
