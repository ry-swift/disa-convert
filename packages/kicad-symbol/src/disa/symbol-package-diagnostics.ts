import { disaSymbolPackageJsonSchema, type DisaRuntimeSchemaIssue } from './symbol-package-schema.js';
import {
  DISA_SYMBOL_PACKAGE_ROOT_KEYS,
  type DisaSymbolPackageRootKey
} from './symbol-package-format.js';
import type {
  DisaArc2D,
  DisaCircle2D,
  DisaFontDefinition,
  DisaLineSegment2D,
  DisaPin,
  DisaPolycurve2D,
  DisaRectangle,
  DisaSymbol,
  DisaSymbolAttribute,
  DisaSymbolPackageDiagnostic,
  DisaSymbolPackageDiagnosticCode,
  DisaSymbolPackageJson,
  DisaSymbolShape,
  DisaSymbolText,
  DisaText2D
} from './symbol-package-types.js';

export function collectDisaSymbolPackageDiagnostics(packageJson: DisaSymbolPackageJson): readonly DisaSymbolPackageDiagnostic[] {
  const diagnostics: DisaSymbolPackageDiagnostic[] = [];
  if (!isDisaRecord(packageJson)) {
    diagnostics.push({
      severity: 'blocking',
      code: 'INVALID_JSON',
      path: '$',
      message: 'DISA SymbolPackage 必须是 JSON 对象'
    });
    return diagnostics;
  }
  collectDisaRuntimeSchemaDiagnostics(packageJson, diagnostics);

  const lineSegments = rootArray<DisaLineSegment2D>(packageJson, 'LineSegment2D', diagnostics);
  const arcs = rootArray<DisaArc2D>(packageJson, 'Arc2D', diagnostics);
  const polycurves = rootArray<DisaPolycurve2D>(packageJson, 'Polycurve2D', diagnostics);
  const rectangles = rootArray<DisaRectangle>(packageJson, 'Rectangle', diagnostics);
  const circles = rootArray<DisaCircle2D>(packageJson, 'Circle2D', diagnostics);
  const fonts = rootArray<DisaFontDefinition>(packageJson, 'FontDefinition', diagnostics);
  const texts = rootArray<DisaText2D>(packageJson, 'Text2D', diagnostics);
  const symbols = rootArray<DisaSymbol>(packageJson, 'Symbol', diagnostics);
  const attributes = rootArray<DisaSymbolAttribute>(packageJson, 'SymbolAttribute', diagnostics);
  const shapes = rootArray<DisaSymbolShape>(packageJson, 'SymbolShape', diagnostics);
  const symbolTexts = rootArray<DisaSymbolText>(packageJson, 'SymbolText', diagnostics);
  const pins = rootArray<DisaPin>(packageJson, 'Pin', diagnostics);
  const allIds = new Set<string>();
  const geometryIds = new Set<string>();
  const textIds = new Set<string>();
  const fontIds = new Set<string>();
  const attributeIds = new Set<string>();
  const renderableIds = new Set<string>();
  const curveSegmentIds = new Set<string>();

  collectUnknownRootDiagnostics(packageJson, diagnostics);
  collectInvalidNumberDiagnostics(packageJson, '$', diagnostics);

  for (const item of lineSegments) {
    registerIdDiagnostic(allIds, item.ID, `LineSegment2D(${item.ID ?? '<missing>'}).ID`, diagnostics);
    geometryIds.add(item.ID);
    curveSegmentIds.add(item.ID);
  }
  for (const item of arcs) {
    registerIdDiagnostic(allIds, item.ID, `Arc2D(${item.ID ?? '<missing>'}).ID`, diagnostics);
    geometryIds.add(item.ID);
    curveSegmentIds.add(item.ID);
  }
  for (const item of polycurves) {
    registerIdDiagnostic(allIds, item.ID, `Polycurve2D(${item.ID ?? '<missing>'}).ID`, diagnostics);
    geometryIds.add(item.ID);
  }
  for (const item of rectangles) {
    registerIdDiagnostic(allIds, item.ID, `Rectangle(${item.ID ?? '<missing>'}).ID`, diagnostics);
    geometryIds.add(item.ID);
  }
  for (const item of circles) {
    registerIdDiagnostic(allIds, item.ID, `Circle2D(${item.ID ?? '<missing>'}).ID`, diagnostics);
    geometryIds.add(item.ID);
  }
  for (const item of fonts) {
    registerIdDiagnostic(allIds, item.ID, `FontDefinition(${item.ID ?? '<missing>'}).ID`, diagnostics);
    fontIds.add(item.ID);
  }
  for (const item of texts) {
    registerIdDiagnostic(allIds, item.ID, `Text2D(${item.ID ?? '<missing>'}).ID`, diagnostics);
    textIds.add(item.ID);
  }
  for (const item of attributes) {
    registerIdDiagnostic(allIds, item.ID, `SymbolAttribute(${item.ID ?? '<missing>'}).ID`, diagnostics);
    attributeIds.add(item.ID);
  }
  for (const item of shapes) {
    registerIdDiagnostic(allIds, item.ID, `SymbolShape(${item.ID ?? '<missing>'}).ID`, diagnostics);
    renderableIds.add(item.ID);
  }
  for (const item of symbolTexts) {
    registerIdDiagnostic(allIds, item.ID, `SymbolText(${item.ID ?? '<missing>'}).ID`, diagnostics);
    renderableIds.add(item.ID);
  }
  for (const item of pins) {
    registerIdDiagnostic(allIds, item.ID, `Pin(${item.ID ?? '<missing>'}).ID`, diagnostics);
    renderableIds.add(item.ID);
  }
  for (const item of symbols) {
    registerIdDiagnostic(allIds, item.ID, `Symbol(${item.ID ?? '<missing>'}).ID`, diagnostics);
  }

  for (const item of polycurves) {
    assertRefsDiagnostic(curveSegmentIds, item.Curve, `Polycurve2D(${item.ID}).Curve`, diagnostics);
  }
  for (const item of texts) {
    assertRefDiagnostic(fontIds, item.FontDefinition, `Text2D(${item.ID}).FontDefinition`, diagnostics);
  }
  for (const item of attributes) {
    assertRefDiagnostic(textIds, item.Text, `SymbolAttribute(${item.ID}).Text`, diagnostics);
  }
  for (const item of shapes) {
    assertRefDiagnostic(geometryIds, item.Shape, `SymbolShape(${item.ID}).Shape`, diagnostics);
  }
  for (const item of symbolTexts) {
    assertRefDiagnostic(textIds, item.Text, `SymbolText(${item.ID}).Text`, diagnostics);
  }
  for (const item of pins) {
    assertRefDiagnostic(attributeIds, item.PinName, `Pin(${item.ID}).PinName`, diagnostics);
    assertRefDiagnostic(attributeIds, item.PinNumber, `Pin(${item.ID}).PinNumber`, diagnostics);
    assertRefsDiagnostic(attributeIds, item.Attribute, `Pin(${item.ID}).Attribute`, diagnostics);
    if (item.PinShape) {
      assertRefDiagnostic(geometryIds, item.PinShape, `Pin(${item.ID}).PinShape`, diagnostics);
    }
  }
  for (const item of symbols) {
    for (const subPart of item.SubPart) {
      assertRefsDiagnostic(renderableIds, subPart.Shapes, `Symbol(${item.ID}).SubPart(${subPart.Name}).Shapes`, diagnostics);
    }
  }

  return diagnostics;
}

/**
 * 对导出的 DISA 对象池做阻断式校验，防止生成悬空 ID 或不可解析结构。
 */
export function validateDisaSymbolPackageJson(packageJson: DisaSymbolPackageJson): void {
  const blocking = collectDisaSymbolPackageDiagnostics(packageJson).find((diagnostic) => diagnostic.severity === 'blocking');
  if (blocking) {
    throw new Error(`DISA SymbolPackage ${blocking.message}`);
  }
}

function rootArray<T>(
  packageJson: DisaSymbolPackageJson,
  key: DisaSymbolPackageRootKey,
  diagnostics: DisaSymbolPackageDiagnostic[]
): readonly T[] {
  const value = (packageJson as Record<string, unknown>)[key];
  if (value === undefined) {
    return [];
  }
  if (Array.isArray(value)) {
    return value.filter((item, index) => {
      if (isDisaRecord(item)) {
        return true;
      }
      diagnostics.push({
        severity: 'blocking',
        code: 'UNKNOWN_OBJECT',
        path: `$.${key}[${index}]`,
        message: `${key}[${index}] 必须是对象`
      });
      return false;
    }) as readonly T[];
  }

  diagnostics.push({
    severity: 'blocking',
    code: 'UNKNOWN_OBJECT',
    path: `$.${key}`,
    message: `${key} 必须是对象数组`
  });
  return [];
}

function collectDisaRuntimeSchemaDiagnostics(
  packageJson: DisaSymbolPackageJson,
  diagnostics: DisaSymbolPackageDiagnostic[]
): void {
  const result = disaSymbolPackageJsonSchema.safeParse(packageJson);
  if (result.success) {
    return;
  }

  for (const issue of result.error.issues) {
    diagnostics.push({
      severity: 'blocking',
      code: disaSchemaIssueCode(issue),
      path: zodPathToDisaPath(issue.path),
      message: `DISA SymbolPackage 结构非法：${issue.message}`
    });
  }
}

function disaSchemaIssueCode(issue: DisaRuntimeSchemaIssue): DisaSymbolPackageDiagnosticCode {
  return issue.code === 'custom' || issue.message.includes('finite') || issue.message.includes('有限数值')
    ? 'INVALID_NUMBER'
    : 'INVALID_JSON';
}

function zodPathToDisaPath(path: readonly (string | number | symbol)[]): string {
  if (path.length === 0) {
    return '$';
  }
  let result = '$';
  for (const segment of path) {
    if (typeof segment === 'number') {
      result += `[${segment}]`;
      continue;
    }
    result += `.${String(segment)}`;
  }
  return result;
}

function collectUnknownRootDiagnostics(
  packageJson: DisaSymbolPackageJson,
  diagnostics: DisaSymbolPackageDiagnostic[]
): void {
  const allowed = new Set<string>(DISA_SYMBOL_PACKAGE_ROOT_KEYS);
  for (const key of Object.keys(packageJson)) {
    if (!allowed.has(key)) {
      diagnostics.push({
        severity: 'blocking',
        code: 'UNKNOWN_ROOT',
        path: `$.${key}`,
        message: `包含未知根对象：${key}`
      });
    }
  }
}

function collectInvalidNumberDiagnostics(
  value: unknown,
  path: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): void {
  if (typeof value === 'number') {
    if (!Number.isFinite(value)) {
      diagnostics.push({
        severity: 'blocking',
        code: 'INVALID_NUMBER',
        path,
        message: `非有限数值：${String(value)}`
      });
    }
    return;
  }

  if (Array.isArray(value)) {
    value.forEach((item, index) => collectInvalidNumberDiagnostics(item, `${path}[${index}]`, diagnostics));
    return;
  }

  if (!value || typeof value !== 'object') {
    return;
  }

  for (const [key, child] of Object.entries(value)) {
    collectInvalidNumberDiagnostics(child, `${path}.${key}`, diagnostics);
  }
}

function isDisaRecord(value: unknown): value is Record<string, unknown> {
  return !!value && typeof value === 'object' && !Array.isArray(value);
}

function registerIdDiagnostic(
  allIds: Set<string>,
  id: string | undefined,
  path: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): void {
  if (!id) {
    diagnostics.push({
      severity: 'blocking',
      code: 'MISSING_FIELD',
      path,
      message: `${path} 缺少 ID`
    });
    return;
  }
  if (allIds.has(id)) {
    diagnostics.push({
      severity: 'blocking',
      code: 'DUPLICATE_ID',
      path,
      elementId: id,
      message: `ID 重复：${id}`
    });
    return;
  }
  allIds.add(id);
}

function assertRefDiagnostic(
  knownIds: ReadonlySet<string>,
  id: string | undefined,
  path: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): void {
  if (!id) {
    diagnostics.push({
      severity: 'blocking',
      code: 'MISSING_FIELD',
      path,
      message: `${path} 缺少引用 ID`
    });
    return;
  }
  if (!knownIds.has(id)) {
    diagnostics.push({
      severity: 'blocking',
      code: 'DANGLING_REF',
      path,
      elementId: id,
      message: `引用悬空：${path} -> ${id}`
    });
  }
}

function assertRefsDiagnostic(
  knownIds: ReadonlySet<string>,
  ids: readonly string[] | undefined,
  path: string,
  diagnostics: DisaSymbolPackageDiagnostic[]
): void {
  if (!ids) {
    diagnostics.push({
      severity: 'blocking',
      code: 'MISSING_FIELD',
      path,
      message: `${path} 缺少引用数组`
    });
    return;
  }
  for (const id of ids) {
    assertRefDiagnostic(knownIds, id, path, diagnostics);
  }
}
