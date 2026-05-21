import { create } from "xmlbuilder2";
import type { SymbolIR } from "../index.js";
import { DISA_SYMBOL_PACKAGE_ROOT_KEYS, DISA_SYMBOL_PACKAGE_XML_NAMESPACE } from "./symbol-package-format.js";
import { toDisaSymbolPackageJson, validateDisaSymbolPackageJson, type DisaSymbolPackageJson, type DisaSymbolPackageSerializeOptions } from "./symbol-package.js";
import { parseDisaSymbolPackageXml } from "./symbol-package-xml.js";
import { isRecord } from "./symbol-package-xml-types.js";

export interface DisaSymbolPackageXmlSerializeOptions extends DisaSymbolPackageSerializeOptions {}

type XmlBuilderNode = ReturnType<typeof create>;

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
      return ['ID', 'IsHomogeneous', 'KicadSymbolIr', 'Name', 'Purpose', 'SubPart', 'Tolerance'];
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

function isSymbolIR(input: DisaSymbolPackageJson | SymbolIR): input is SymbolIR {
  return 'units' in input && 'name' in input && 'id' in input;
}
