import type { SExprList, SourceSpan } from "@kicad-interop/sexpr";
import type {
  ArcAst,
  CircleAst,
  FillStyle,
  GraphicItemIR,
  KicadPoint,
  PolylineAst,
  RectangleAst,
  StrokeStyle,
  TextAst,
  TextEffects
} from "../index.js";
import type {
  DisaArc2D,
  DisaCircle2D,
  DisaElectricalType,
  DisaFontAlign,
  DisaFontDefinition,
  DisaLineSegment2D,
  DisaPin,
  DisaPoint2D,
  DisaPolycurve2D,
  DisaRectangle,
  DisaSymbolAttribute,
  DisaSymbolPackageDiagnostic,
  DisaSymbolPackageJson,
  DisaSymbolShape,
  DisaSymbolText,
  DisaText2D
} from "./symbol-package.js";

export interface DisaObjectIndex {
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

const EMPTY_SPAN: SourceSpan = {
  start: { offset: 0, line: 1, column: 1 },
  end: { offset: 0, line: 1, column: 1 }
};

export function createRectangleGraphic(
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

export function createCircleGraphic(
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

export function createPolylineGraphic(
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

export function createArcGraphic(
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

export function createTextGraphic(id: string, text: DisaText2D, index: DisaObjectIndex): GraphicItemIR {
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

export function resolveAttribute(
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

export function attributeValue(attribute: DisaSymbolAttribute | undefined, index: DisaObjectIndex): string {
  if (!attribute) {
    return '';
  }
  const text = index.texts.get(attribute.Text);
  return attribute.Value || text?.Text || '';
}

export function effectsFromAttribute(attribute: DisaSymbolAttribute | undefined, index: DisaObjectIndex): TextEffects {
  const text = attribute ? index.texts.get(attribute.Text) : undefined;
  return text
    ? effectsFromText(text, index, attribute?.ValueVisible === true)
    : { hidden: true, unknownEntries: [] };
}

export function effectsFromText(text: DisaText2D, index: DisaObjectIndex, visible: boolean): TextEffects {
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

export function justifyFromAlign(align: DisaFontAlign | undefined): readonly string[] {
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

export function pointsFromLineSegments(lines: readonly DisaLineSegment2D[]): readonly DisaPoint2D[] {
  if (lines.length === 0) {
    return [];
  }
  const points: DisaPoint2D[] = [lines[0]!.StartPoint];
  for (const line of lines) {
    points.push(line.EndPoint);
  }
  return dedupeAdjacentPoints(points);
}

export function dedupeAdjacentPoints(points: readonly DisaPoint2D[]): readonly DisaPoint2D[] {
  const result: DisaPoint2D[] = [];
  for (const point of points) {
    const previous = result.at(-1);
    if (!previous || previous.X !== point.X || previous.Y !== point.Y) {
      result.push(point);
    }
  }
  return result;
}

export function strokeFromShape(shape: DisaSymbolShape): StrokeStyle {
  return {
    width: shape.LineVisible ? shape.LineWidth : 0,
    type: shape.LineVisible ? 'default' : 'none',
    color: colorFromDisa(shape.LineColor),
    unknownEntries: []
  };
}

export function fillFromShape(shape: DisaSymbolShape): FillStyle {
  return {
    type: shape.FillVisible && shape.FillStyle === 'Solid' ? 'background' : 'none',
    color: colorFromDisa(shape.FillColor),
    unknownEntries: []
  };
}

export function colorFromDisa(color: string): readonly number[] {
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

export function pointFromDisa(point: DisaPoint2D): KicadPoint {
  return {
    x: point.X,
    y: point.Y
  };
}

export function pointOnArc(arc: DisaArc2D, angle: number): KicadPoint {
  return {
    x: arc.CenterPoint.X + Math.cos(angle) * arc.Radius,
    y: arc.CenterPoint.Y + Math.sin(angle) * arc.Radius
  };
}

export function midAngle(start: number, end: number): number {
  const delta = Math.atan2(Math.sin(end - start), Math.cos(end - start));
  return start + delta / 2;
}

export function radiansToDegrees(radians: number): number {
  const degrees = (radians * 180) / Math.PI;
  const normalized = ((degrees % 360) + 360) % 360;
  return roundMm(normalized);
}

export function roundMm(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

export function mapElectricalType(type: DisaElectricalType): string {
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

export function createDanglingDiagnostic(elementId: string, path: string): DisaSymbolPackageDiagnostic {
  return {
    severity: 'blocking',
    code: 'DANGLING_REF',
    elementId,
    path,
    message: `引用悬空：${path} -> ${elementId}`
  };
}

export function createObjectIndex(packageJson: DisaSymbolPackageJson): DisaObjectIndex {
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

export function mapById<TItem extends { readonly ID: string }>(items: readonly TItem[] | undefined): ReadonlyMap<string, TItem> {
  return new Map((items ?? []).map((item) => [item.ID, item]));
}

export function emptySource(): SExprList {
  return {
    kind: 'list',
    items: [],
    span: EMPTY_SPAN
  };
}
