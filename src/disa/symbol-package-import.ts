import type { SExprList, SourceSpan } from '../sexpr/index.js';
import type {
  ArcAst,
  CircleAst,
  FillStyle,
  GraphicItemIR,
  KicadAt,
  KicadPoint,
  PinIR,
  PolylineAst,
  RectangleAst,
  StrokeStyle,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR,
  TextAst,
  TextEffects
} from '../kicad/index.js';
import {
  collectDisaSymbolPackageDiagnostics,
  type DisaArc2D,
  type DisaCircle2D,
  type DisaElectricalType,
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
  type DisaSymbolShape,
  type DisaSymbolText,
  type DisaText2D
} from './symbol-package.js';

export interface DisaSymbolLibraryImportResult {
  readonly library: SymbolLibraryIR;
  readonly diagnostics: readonly DisaSymbolPackageDiagnostic[];
}

export interface DisaSymbolImportResult {
  readonly symbol?: SymbolIR;
  readonly diagnostics: readonly DisaSymbolPackageDiagnostic[];
}

interface DisaObjectIndex {
  readonly lineSegments: ReadonlyMap<string, DisaLineSegment2D>;
  readonly arcs: ReadonlyMap<string, DisaArc2D>;
  readonly polycurves: ReadonlyMap<string, DisaPolycurve2D>;
  readonly rectangles: ReadonlyMap<string, DisaRectangle>;
  readonly circles: ReadonlyMap<string, DisaCircle2D>;
  readonly fonts: ReadonlyMap<string, DisaFontDefinition>;
  readonly texts: ReadonlyMap<string, DisaText2D>;
  readonly attributes: ReadonlyMap<string, DisaSymbolAttribute>;
  readonly shapes: ReadonlyMap<string, DisaSymbolShape>;
  readonly symbolTexts: ReadonlyMap<string, DisaSymbolText>;
  readonly pins: ReadonlyMap<string, DisaPin>;
}

type RenderableConversion =
  | { readonly kind: 'graphic'; readonly item: GraphicItemIR }
  | { readonly kind: 'pin'; readonly item: PinIR };

const EMPTY_SPAN: SourceSpan = {
  start: { offset: 0, line: 1, column: 1 },
  end: { offset: 0, line: 1, column: 1 }
};

/**
 * 将 DISA SymbolPackage canonical 对象池导入为 Web 端唯一业务真相 `SymbolLibraryIR`。
 *
 * @param packageJson DISA canonical 对象池，可来自 XML 或 JSON DSYM。
 * @returns 可渲染符号库和诊断；调用方应在存在 blocking 诊断时阻止替换当前工作台。
 */
export function toSymbolLibraryIRFromDisa(packageJson: DisaSymbolPackageJson): DisaSymbolLibraryImportResult {
  const diagnostics: DisaSymbolPackageDiagnostic[] = [...collectDisaSymbolPackageDiagnostics(packageJson)];
  const index = createObjectIndex(packageJson);
  const symbols: SymbolIR[] = [];

  for (const symbol of packageJson.Symbol ?? []) {
    const result = toSymbolIRFromDisaSymbolWithIndex(packageJson, symbol, index);
    diagnostics.push(...result.diagnostics);
    if (result.symbol) {
      symbols.push(result.symbol);
    }
  }

  return {
    library: {
      generator: 'disa-symbol-package',
      symbols
    },
    diagnostics
  };
}

/**
 * 将单个 DISA Symbol 对象转换为 `SymbolIR`，主要供测试和后续精细化导入复用。
 */
export function toSymbolIRFromDisaSymbol(
  packageJson: DisaSymbolPackageJson,
  symbol: DisaSymbol
): DisaSymbolImportResult {
  return toSymbolIRFromDisaSymbolWithIndex(packageJson, symbol, createObjectIndex(packageJson));
}

function toSymbolIRFromDisaSymbolWithIndex(
  packageJson: DisaSymbolPackageJson,
  symbol: DisaSymbol,
  index: DisaObjectIndex
): DisaSymbolImportResult {
  const diagnostics: DisaSymbolPackageDiagnostic[] = [];
  if (symbol.Purpose !== 'Component' && symbol.Purpose !== 'Netflag' && symbol.Purpose !== 'Netport') {
    diagnostics.push({
      severity: 'blocking',
      code: 'UNSUPPORTED_OBJECT',
      elementId: symbol.ID,
      path: `Symbol(${symbol.ID}).Purpose`,
      message: `不支持导入 DISA Symbol Purpose：${symbol.Purpose}`
    });
  }

  const units = symbol.SubPart.map((subPart, indexInSymbol) => convertSubPart(symbol, subPart, indexInSymbol, index, diagnostics));
  return {
    symbol: {
      id: `disa:symbol:${symbol.ID}`,
      name: symbol.Name || symbol.ID,
      properties: [],
      pinNames: { offset: 0.508, unknownEntries: [] },
      pinNumbers: { unknownEntries: [] },
      units
    },
    diagnostics
  };
}

function convertSubPart(
  symbol: DisaSymbol,
  subPart: DisaSymbol['SubPart'][number],
  indexInSymbol: number,
  index: DisaObjectIndex,
  diagnostics: DisaSymbolPackageDiagnostic[]
): SymbolUnitIR {
  const graphics: GraphicItemIR[] = [];
  const pins: PinIR[] = [];

  for (const ref of subPart.Shapes) {
    const converted = convertRenderable(ref, index, diagnostics);
    if (!converted) {
      diagnostics.push({
        severity: 'blocking',
        code: 'DANGLING_REF',
        elementId: ref,
        path: `Symbol(${symbol.ID}).SubPart(${subPart.Name}).Shapes`,
        message: `DISA SubPart 引用缺失：${ref}`
      });
      continue;
    }
    if (converted.kind === 'pin') {
      pins.push(converted.item);
    } else {
      graphics.push(converted.item);
    }
  }

  return {
    id: `disa:symbol:${symbol.ID}/unit:${subPart.Name || indexInSymbol + 1}`,
    name: subPart.Name || String(indexInSymbol + 1),
    graphics,
    pins
  };
}

function convertRenderable(
  ref: string,
  index: DisaObjectIndex,
  diagnostics: DisaSymbolPackageDiagnostic[]
): RenderableConversion | undefined {
  const shape = index.shapes.get(ref);
  if (shape) {
    return convertSymbolShape(shape, index, diagnostics);
  }

  const symbolText = index.symbolTexts.get(ref);
  if (symbolText) {
    const text = index.texts.get(symbolText.Text);
    if (!text) {
      diagnostics.push(createDanglingDiagnostic(symbolText.Text, `SymbolText(${symbolText.ID}).Text`));
      return undefined;
    }
    return { kind: 'graphic', item: createTextGraphic(`disa:symbol-text:${symbolText.ID}`, text, index) };
  }

  const pin = index.pins.get(ref);
  if (pin) {
    return { kind: 'pin', item: convertPin(pin, index, diagnostics) };
  }

  return undefined;
}

function convertSymbolShape(
  shape: DisaSymbolShape,
  index: DisaObjectIndex,
  diagnostics: DisaSymbolPackageDiagnostic[]
): RenderableConversion | undefined {
  const stroke = strokeFromShape(shape);
  const fill = fillFromShape(shape);
  const rectangle = index.rectangles.get(shape.Shape);
  if (rectangle) {
    return { kind: 'graphic', item: createRectangleGraphic(shape, rectangle, stroke, fill) };
  }

  const circle = index.circles.get(shape.Shape);
  if (circle) {
    return { kind: 'graphic', item: createCircleGraphic(shape, circle, stroke, fill) };
  }

  const lineSegment = index.lineSegments.get(shape.Shape);
  if (lineSegment) {
    return { kind: 'graphic', item: createPolylineGraphic(shape.ID, [lineSegment.StartPoint, lineSegment.EndPoint], stroke, fill) };
  }

  const arc = index.arcs.get(shape.Shape);
  if (arc) {
    return { kind: 'graphic', item: createArcGraphic(shape.ID, arc, stroke, fill) };
  }

  const polycurve = index.polycurves.get(shape.Shape);
  if (polycurve) {
    return convertPolycurveShape(shape, polycurve, index, stroke, fill, diagnostics);
  }

  diagnostics.push(createDanglingDiagnostic(shape.Shape, `SymbolShape(${shape.ID}).Shape`));
  return undefined;
}

function convertPolycurveShape(
  shape: DisaSymbolShape,
  polycurve: DisaPolycurve2D,
  index: DisaObjectIndex,
  stroke: StrokeStyle,
  fill: FillStyle,
  diagnostics: DisaSymbolPackageDiagnostic[]
): RenderableConversion | undefined {
  const lines: DisaLineSegment2D[] = [];
  const arcs: DisaArc2D[] = [];
  for (const curveRef of polycurve.Curve) {
    const line = index.lineSegments.get(curveRef);
    const arc = index.arcs.get(curveRef);
    if (line) {
      lines.push(line);
      continue;
    }
    if (arc) {
      arcs.push(arc);
      continue;
    }
    diagnostics.push(createDanglingDiagnostic(curveRef, `Polycurve2D(${polycurve.ID}).Curve`));
  }

  if (arcs.length === 1 && lines.length === 0) {
    return { kind: 'graphic', item: createArcGraphic(shape.ID, arcs[0]!, stroke, fill) };
  }
  if (arcs.length > 0) {
    diagnostics.push({
      severity: 'warning',
      code: 'UNSUPPORTED_GEOMETRY',
      elementId: polycurve.ID,
      path: `Polycurve2D(${polycurve.ID}).Curve`,
      message: '混合 Arc2D/LineSegment2D 的 Polycurve2D 已只导入线段子集'
    });
  }

  const points = pointsFromLineSegments(lines);
  if (points.length < 2) {
    diagnostics.push({
      severity: 'warning',
      code: 'UNSUPPORTED_GEOMETRY',
      elementId: polycurve.ID,
      path: `Polycurve2D(${polycurve.ID}).Curve`,
      message: 'Polycurve2D 没有足够线段可导入为 KiCad polyline'
    });
    return undefined;
  }
  return { kind: 'graphic', item: createPolylineGraphic(shape.ID, points, stroke, fill) };
}

function convertPin(
  pin: DisaPin,
  index: DisaObjectIndex,
  diagnostics: DisaSymbolPackageDiagnostic[]
): PinIR {
  const nameAttribute = resolveAttribute(pin.PinName, `Pin(${pin.ID}).PinName`, index, diagnostics);
  const numberAttribute = resolveAttribute(pin.PinNumber, `Pin(${pin.ID}).PinNumber`, index, diagnostics);
  if (pin.PinShape) {
    diagnostics.push({
      severity: 'warning',
      code: 'UNSUPPORTED_GEOMETRY',
      elementId: pin.ID,
      path: `Pin(${pin.ID}).PinShape`,
      message: 'DISA PinShape 暂不映射为 KiCad pin graphicStyle，已按 line 导入'
    });
  }

  return {
    id: `disa:pin:${pin.ID}`,
    electricalType: mapElectricalType(pin.ElectricalType),
    graphicStyle: 'line',
    at: {
      ...pointFromDisa(pin.Location),
      rotation: radiansToDegrees(pin.Rotation)
    },
    length: pin.PinLength,
    hidden: pin.PinVisible !== true,
    name: attributeValue(nameAttribute, index),
    number: attributeValue(numberAttribute, index),
    nameEffects: effectsFromAttribute(nameAttribute, index),
    numberEffects: effectsFromAttribute(numberAttribute, index)
  };
}

function createRectangleGraphic(
  shape: DisaSymbolShape,
  rectangle: DisaRectangle,
  stroke: StrokeStyle,
  fill: FillStyle
): GraphicItemIR {
  const ast: RectangleAst = {
    kind: 'rectangle',
    start: pointFromDisa(rectangle.Position),
    end: {
      x: rectangle.Position.X + rectangle.Width,
      y: rectangle.Position.Y - rectangle.Height
    },
    stroke,
    fill,
    unknownEntries: [],
    source: emptySource()
  };
  return { id: `disa:shape:${shape.ID}/rectangle:${rectangle.ID}`, kind: 'rectangle', ast };
}

function createCircleGraphic(
  shape: DisaSymbolShape,
  circle: DisaCircle2D,
  stroke: StrokeStyle,
  fill: FillStyle
): GraphicItemIR {
  const ast: CircleAst = {
    kind: 'circle',
    center: pointFromDisa(circle.CenterPoint),
    radius: circle.Radius,
    stroke,
    fill,
    unknownEntries: [],
    source: emptySource()
  };
  return { id: `disa:shape:${shape.ID}/circle:${circle.ID}`, kind: 'circle', ast };
}

function createPolylineGraphic(
  shapeId: string,
  points: readonly DisaPoint2D[],
  stroke: StrokeStyle,
  fill: FillStyle
): GraphicItemIR {
  const ast: PolylineAst = {
    kind: 'polyline',
    points: points.map(pointFromDisa),
    stroke,
    fill,
    unknownEntries: [],
    source: emptySource()
  };
  return { id: `disa:shape:${shapeId}/polyline`, kind: 'polyline', ast };
}

function createArcGraphic(
  shapeId: string,
  arc: DisaArc2D,
  stroke: StrokeStyle,
  fill: FillStyle
): GraphicItemIR {
  const ast: ArcAst = {
    kind: 'arc',
    start: pointOnArc(arc, arc.StartAngle),
    mid: pointOnArc(arc, midAngle(arc.StartAngle, arc.EndAngle)),
    end: pointOnArc(arc, arc.EndAngle),
    stroke,
    fill,
    unknownEntries: [],
    source: emptySource()
  };
  return { id: `disa:shape:${shapeId}/arc:${arc.ID}`, kind: 'arc', ast };
}

function createTextGraphic(id: string, text: DisaText2D, index: DisaObjectIndex): GraphicItemIR {
  const ast: TextAst = {
    kind: 'text',
    value: text.Text,
    at: {
      ...pointFromDisa(text.OriginPoint),
      rotation: radiansToDegrees(text.Rotation)
    },
    effects: effectsFromText(text, index, true),
    unknownEntries: [],
    source: emptySource()
  };
  return { id, kind: 'text', ast };
}

function resolveAttribute(
  attributeId: string,
  path: string,
  index: DisaObjectIndex,
  diagnostics: DisaSymbolPackageDiagnostic[]
): DisaSymbolAttribute | undefined {
  const attribute = index.attributes.get(attributeId);
  if (!attribute) {
    diagnostics.push(createDanglingDiagnostic(attributeId, path));
  }
  return attribute;
}

function attributeValue(attribute: DisaSymbolAttribute | undefined, index: DisaObjectIndex): string {
  if (!attribute) {
    return '';
  }
  const text = index.texts.get(attribute.Text);
  return attribute.Value || text?.Text || '';
}

function effectsFromAttribute(attribute: DisaSymbolAttribute | undefined, index: DisaObjectIndex): TextEffects {
  const text = attribute ? index.texts.get(attribute.Text) : undefined;
  return text
    ? effectsFromText(text, index, attribute?.ValueVisible === true)
    : { hidden: true, unknownEntries: [] };
}

function effectsFromText(text: DisaText2D, index: DisaObjectIndex, visible: boolean): TextEffects {
  const font = index.fonts.get(text.FontDefinition);
  return {
    font: {
      size: { x: text.FontSize, y: text.FontSize },
      ...(font?.FontFamily ? { face: font.FontFamily } : {}),
      ...(font?.Italic === true ? { italic: true } : {}),
      ...(font && font.Weight >= 700 ? { bold: true } : {})
    },
    justify: justifyFromAlign(font?.Align),
    hidden: !visible,
    unknownEntries: []
  };
}

function justifyFromAlign(align: DisaFontAlign | undefined): readonly string[] {
  switch (align) {
    case 'BottomLeft':
      return ['left', 'bottom'];
    case 'BottomCenter':
      return ['bottom'];
    case 'CenterLeft':
      return ['left'];
    case 'CenterRight':
      return ['right'];
    case 'TopCenter':
      return ['top'];
    default:
      return [];
  }
}

function pointsFromLineSegments(lines: readonly DisaLineSegment2D[]): readonly DisaPoint2D[] {
  if (lines.length === 0) {
    return [];
  }
  const points: DisaPoint2D[] = [lines[0]!.StartPoint];
  for (const line of lines) {
    points.push(line.EndPoint);
  }
  return dedupeAdjacentPoints(points);
}

function dedupeAdjacentPoints(points: readonly DisaPoint2D[]): readonly DisaPoint2D[] {
  const result: DisaPoint2D[] = [];
  for (const point of points) {
    const previous = result.at(-1);
    if (!previous || previous.X !== point.X || previous.Y !== point.Y) {
      result.push(point);
    }
  }
  return result;
}

function strokeFromShape(shape: DisaSymbolShape): StrokeStyle {
  return {
    width: shape.LineVisible ? shape.LineWidth : 0,
    type: shape.LineVisible ? 'default' : 'none',
    color: colorFromDisa(shape.LineColor),
    unknownEntries: []
  };
}

function fillFromShape(shape: DisaSymbolShape): FillStyle {
  return {
    type: shape.FillVisible && shape.FillStyle === 'Solid' ? 'background' : 'none',
    color: colorFromDisa(shape.FillColor),
    unknownEntries: []
  };
}

function colorFromDisa(color: string): readonly number[] {
  const normalized = color.trim();
  if (!/^[0-9a-f]{6}([0-9a-f]{2})?$/iu.test(normalized)) {
    return [0, 0, 0, 255];
  }
  return [
    Number.parseInt(normalized.slice(0, 2), 16),
    Number.parseInt(normalized.slice(2, 4), 16),
    Number.parseInt(normalized.slice(4, 6), 16),
    normalized.length >= 8 ? Number.parseInt(normalized.slice(6, 8), 16) : 255
  ];
}

function pointFromDisa(point: DisaPoint2D): KicadPoint {
  return {
    x: point.X,
    y: point.Y
  };
}

function pointOnArc(arc: DisaArc2D, angle: number): KicadPoint {
  return {
    x: arc.CenterPoint.X + Math.cos(angle) * arc.Radius,
    y: arc.CenterPoint.Y + Math.sin(angle) * arc.Radius
  };
}

function midAngle(start: number, end: number): number {
  const delta = Math.atan2(Math.sin(end - start), Math.cos(end - start));
  return start + delta / 2;
}

function radiansToDegrees(radians: number): number {
  const degrees = (radians * 180) / Math.PI;
  const normalized = ((degrees % 360) + 360) % 360;
  return roundMm(normalized);
}

function roundMm(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

function mapElectricalType(type: DisaElectricalType): string {
  switch (type) {
    case 'Input':
      return 'input';
    case 'Output':
      return 'output';
    case 'Bidirectional':
      return 'bidirectional';
    case 'ThreeState':
      return 'tri_state';
    case 'Passive':
      return 'passive';
    case 'Power':
      return 'power_in';
    case 'OpenCollector':
      return 'open_collector';
    default:
      return 'unspecified';
  }
}

function createDanglingDiagnostic(elementId: string, path: string): DisaSymbolPackageDiagnostic {
  return {
    severity: 'blocking',
    code: 'DANGLING_REF',
    elementId,
    path,
    message: `引用悬空：${path} -> ${elementId}`
  };
}

function createObjectIndex(packageJson: DisaSymbolPackageJson): DisaObjectIndex {
  return {
    lineSegments: mapById(packageJson.LineSegment2D),
    arcs: mapById(packageJson.Arc2D),
    polycurves: mapById(packageJson.Polycurve2D),
    rectangles: mapById(packageJson.Rectangle),
    circles: mapById(packageJson.Circle2D),
    fonts: mapById(packageJson.FontDefinition),
    texts: mapById(packageJson.Text2D),
    attributes: mapById(packageJson.SymbolAttribute),
    shapes: mapById(packageJson.SymbolShape),
    symbolTexts: mapById(packageJson.SymbolText),
    pins: mapById(packageJson.Pin)
  };
}

function mapById<TItem extends { readonly ID: string }>(items: readonly TItem[] | undefined): ReadonlyMap<string, TItem> {
  return new Map((items ?? []).map((item) => [item.ID, item]));
}

function emptySource(): SExprList {
  return {
    kind: 'list',
    items: [],
    span: EMPTY_SPAN
  };
}
