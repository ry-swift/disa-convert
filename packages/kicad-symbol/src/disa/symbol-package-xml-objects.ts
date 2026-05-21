import { DISA_SYMBOL_PACKAGE_ROOT_KEYS } from "./symbol-package-format.js";
import type {
  DisaArc2D,
  DisaCircle2D,
  DisaFontAlign,
  DisaFontDefinition,
  DisaLineSegment2D,
  DisaPin,
  DisaPoint2D,
  DisaPolycurve2D,
  DisaRectangle,
  DisaSymbol,
  DisaSymbolAttribute,
  DisaSymbolPackageDiagnostic,
  DisaSymbolPackageJson,
  DisaSymbolPackageRootKey,
  DisaSymbolShape,
  DisaSymbolSubPart,
  DisaSymbolText,
  DisaSymbolTolerance,
  DisaText2D
} from "./symbol-package.js";
import type { XmlElement } from "./symbol-package-xml-types.js";

export function xmlRootToPackageJson(root: XmlElement, diagnostics: DisaSymbolPackageDiagnostic[]): DisaSymbolPackageJson {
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
  const kicadSymbolIr = stringField(element, 'KicadSymbolIr');
  return {
    ID: stringField(element, 'ID'),
    IsHomogeneous: booleanField(element, 'IsHomogeneous'),
    ...(kicadSymbolIr ? { KicadSymbolIr: kicadSymbolIr } : {}),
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
