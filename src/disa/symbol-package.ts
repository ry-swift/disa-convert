import { z } from 'zod';
import type {
  ArcAst,
  BezierAst,
  CircleAst,
  FillStyle,
  GraphicItemIR,
  KicadAt,
  KicadPoint,
  PinIR,
  PolylineAst,
  PropertyIR,
  RectangleAst,
  StrokeStyle,
  SymbolIR,
  SymbolUnitIR,
  TextAst,
  TextEffects
} from '../kicad/index.js';

export const DISA_SYMBOL_PACKAGE_JSON_EXTENSION = '.json.dsym';
export const DISA_SYMBOL_PACKAGE_JSON_MIME_TYPE = 'application/json;charset=utf-8';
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

export interface DisaPoint2D {
  readonly X: number;
  readonly Y: number;
}

export interface DisaLineSegment2D {
  readonly ID: string;
  readonly EndPoint: DisaPoint2D;
  readonly StartPoint: DisaPoint2D;
}

export interface DisaArc2D {
  readonly ID: string;
  readonly CenterPoint: DisaPoint2D;
  readonly EndAngle: number;
  readonly Radius: number;
  readonly StartAngle: number;
}

export interface DisaPolycurve2D {
  readonly ID: string;
  readonly Curve: readonly string[];
}

export interface DisaRectangle {
  readonly ID: string;
  readonly Height: number;
  readonly Position: DisaPoint2D;
  readonly Rotation: number;
  readonly Width: number;
}

export interface DisaCircle2D {
  readonly ID: string;
  readonly CenterPoint: DisaPoint2D;
  readonly Radius: number;
}

export type DisaFontAlign =
  | 'BottomCenter'
  | 'BottomLeft'
  | 'Center'
  | 'CenterLeft'
  | 'CenterRight'
  | 'TopCenter';

export interface DisaFontDefinition {
  readonly ID: string;
  readonly Align: DisaFontAlign;
  readonly CharSpace: number;
  readonly FontFamily: string;
  readonly Italic: boolean;
  readonly LineSpace: number;
  readonly Overline: boolean;
  readonly Strikenout: boolean;
  readonly Underline: boolean;
  readonly Width: number;
  readonly Weight: number;
}

export interface DisaText2D {
  readonly ID: string;
  readonly FontDefinition: string;
  readonly FontSize: number;
  readonly Mirror: boolean;
  readonly OriginPoint: DisaPoint2D;
  readonly Rotation: number;
  readonly Text: string;
}

export interface DisaSymbolTolerance {
  readonly IsZero: boolean;
  readonly LimitsValue: number;
  readonly ToleranceType: 'DistanceTolerance';
}

export interface DisaSymbolSubPart {
  readonly Name: string;
  readonly Shapes: readonly string[];
}

export interface DisaSymbol {
  readonly ID: string;
  readonly IsHomogeneous: boolean;
  readonly Name: string;
  readonly Purpose: 'Component' | 'Drawing' | 'Netflag' | 'Netport';
  readonly SubPart: readonly DisaSymbolSubPart[];
  readonly Tolerance: readonly DisaSymbolTolerance[];
}

export interface DisaSymbolAttribute {
  readonly ID: string;
  readonly Depth: number;
  readonly FillColor: string;
  readonly Key: string;
  readonly KeyVisible: boolean;
  readonly Text: string;
  readonly Value: string;
  readonly ValueVisible: boolean;
}

export interface DisaSymbolShape {
  readonly ID: string;
  readonly Depth: number;
  readonly FillColor: string;
  readonly FillLineWidth: number;
  readonly FillStyle: 'None' | 'Solid';
  readonly FillVisible: boolean;
  readonly LineColor: string;
  readonly LineStyle: 'Solid';
  readonly LineVisible: boolean;
  readonly LineWidth: number;
  readonly Mirror: boolean;
  readonly Shape: string;
}

export interface DisaSymbolText {
  readonly ID: string;
  readonly Depth: number;
  readonly FillColor: string;
  readonly Text: string;
}

export type DisaElectricalType =
  | 'Input'
  | 'Output'
  | 'Bidirectional'
  | 'ThreeState'
  | 'Passive'
  | 'Power'
  | 'OpenCollector'
  | 'Undefined';

export interface DisaPin {
  readonly ID: string;
  readonly Attribute: readonly string[];
  readonly Depth: number;
  readonly ElectricalType: DisaElectricalType;
  readonly Location: DisaPoint2D;
  readonly PinColor: string;
  readonly PinLength: number;
  readonly PinName: string;
  readonly PinNumber: string;
  readonly PinShape?: string;
  readonly PinVisible: boolean;
  readonly Rotation: number;
}

export interface DisaSymbolPackageJson {
  readonly LineSegment2D?: readonly DisaLineSegment2D[];
  readonly Arc2D?: readonly DisaArc2D[];
  readonly Polycurve2D?: readonly DisaPolycurve2D[];
  readonly Rectangle?: readonly DisaRectangle[];
  readonly Circle2D?: readonly DisaCircle2D[];
  readonly FontDefinition?: readonly DisaFontDefinition[];
  readonly Text2D?: readonly DisaText2D[];
  readonly Symbol?: readonly DisaSymbol[];
  readonly SymbolAttribute?: readonly DisaSymbolAttribute[];
  readonly SymbolShape?: readonly DisaSymbolShape[];
  readonly SymbolText?: readonly DisaSymbolText[];
  readonly Pin?: readonly DisaPin[];
}

export interface DisaSymbolPackageWarning {
  readonly code: 'BEZIER_FLATTENED' | 'INVALID_ARC_FLATTENED';
  readonly elementId: string;
  readonly message: string;
}

export type DisaSymbolPackageDiagnosticSeverity = 'blocking' | 'warning';

export type DisaSymbolPackageDiagnosticCode =
  | 'UNKNOWN_ROOT'
  | 'UNKNOWN_OBJECT'
  | 'DUPLICATE_ID'
  | 'DANGLING_REF'
  | 'INVALID_NUMBER'
  | 'MISSING_FIELD'
  | 'UNSUPPORTED_OBJECT'
  | 'UNSUPPORTED_GEOMETRY'
  | 'XML_NAMESPACE_MISMATCH'
  | 'XML_PARSE_ERROR'
  | 'XML_UNSAFE_CONSTRUCT'
  | 'INVALID_JSON'
  | 'LOSSY_CONVERSION'
  | DisaSymbolPackageWarning['code'];

export interface DisaSymbolPackageDiagnostic {
  readonly severity: DisaSymbolPackageDiagnosticSeverity;
  readonly code: DisaSymbolPackageDiagnosticCode;
  readonly message: string;
  readonly path?: string;
  readonly elementId?: string;
}

export interface DisaSymbolPackageParseResult {
  readonly packageJson: DisaSymbolPackageJson;
  readonly diagnostics: readonly DisaSymbolPackageDiagnostic[];
}

export interface DisaSymbolPackageJsonOptions {
  readonly bezierToleranceMm?: number;
  readonly onWarning?: (warning: DisaSymbolPackageWarning) => void;
}

export interface DisaSymbolPackageSerializeOptions extends DisaSymbolPackageJsonOptions {
  readonly space?: number;
  readonly trailingNewline?: boolean;
}

interface BuildState {
  readonly ids: DisaIdFactory;
  readonly lineSegments: DisaLineSegment2D[];
  readonly arcs: DisaArc2D[];
  readonly polycurves: DisaPolycurve2D[];
  readonly rectangles: DisaRectangle[];
  readonly circles: DisaCircle2D[];
  readonly fonts: DisaFontDefinition[];
  readonly texts: DisaText2D[];
  readonly symbols: DisaSymbol[];
  readonly attributes: DisaSymbolAttribute[];
  readonly shapes: DisaSymbolShape[];
  readonly symbolTexts: DisaSymbolText[];
  readonly pins: DisaPin[];
  readonly options: Required<Pick<DisaSymbolPackageJsonOptions, 'bezierToleranceMm'>> & DisaSymbolPackageJsonOptions;
  depth: number;
}

interface GeometryRef {
  readonly id: string;
  readonly kind: 'curve' | 'shape';
}

interface CircleGeometry {
  readonly center: KicadPoint;
  readonly radius: number;
}

const DEFAULT_LINE_COLOR = 'A00000FF';
const DEFAULT_PIN_COLOR = '880000FF';
const DEFAULT_TEXT_COLOR = '000000FF';
const DEFAULT_FILL_COLOR = '00000000';
const DEFAULT_LINE_WIDTH_MM = 0.254;
const DEFAULT_FONT_SIZE_MM = 1.27;
const DEFAULT_PIN_TEXT_SIZE_MM = 1.016;
const DEFAULT_PIN_NAME_OFFSET_MM = 0.508;
const DEFAULT_BEZIER_TOLERANCE_MM = 0.01;
const TWO_PI = Math.PI * 2;
const DISA_FONT_ALIGN_VALUES = [
  'BottomCenter',
  'BottomLeft',
  'Center',
  'CenterLeft',
  'CenterRight',
  'TopCenter'
] as const;
const DISA_SYMBOL_PURPOSE_VALUES = ['Component', 'Drawing', 'Netflag', 'Netport'] as const;
const DISA_TOLERANCE_TYPE_VALUES = ['DistanceTolerance'] as const;
const DISA_FILL_STYLE_VALUES = ['None', 'Solid'] as const;
const DISA_LINE_STYLE_VALUES = ['Solid'] as const;
const DISA_ELECTRICAL_TYPE_VALUES = [
  'Input',
  'Output',
  'Bidirectional',
  'ThreeState',
  'Passive',
  'Power',
  'OpenCollector',
  'Undefined'
] as const;
const disaFiniteNumberSchema = z.number().refine(Number.isFinite, '必须是有限数值');
const disaPointSchema = z.object({
  X: disaFiniteNumberSchema.optional(),
  Y: disaFiniteNumberSchema.optional()
}).passthrough();
const disaSymbolPackageJsonSchema = z.object({
  LineSegment2D: z.array(z.object({
    ID: z.string().optional(),
    EndPoint: disaPointSchema.optional(),
    StartPoint: disaPointSchema.optional()
  }).passthrough()).optional(),
  Arc2D: z.array(z.object({
    ID: z.string().optional(),
    CenterPoint: disaPointSchema.optional(),
    EndAngle: disaFiniteNumberSchema.optional(),
    Radius: disaFiniteNumberSchema.optional(),
    StartAngle: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  Polycurve2D: z.array(z.object({
    ID: z.string().optional(),
    Curve: z.array(z.string()).optional()
  }).passthrough()).optional(),
  Rectangle: z.array(z.object({
    ID: z.string().optional(),
    Height: disaFiniteNumberSchema.optional(),
    Position: disaPointSchema.optional(),
    Rotation: disaFiniteNumberSchema.optional(),
    Width: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  Circle2D: z.array(z.object({
    ID: z.string().optional(),
    CenterPoint: disaPointSchema.optional(),
    Radius: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  FontDefinition: z.array(z.object({
    ID: z.string().optional(),
    Align: z.enum(DISA_FONT_ALIGN_VALUES).optional(),
    CharSpace: disaFiniteNumberSchema.optional(),
    FontFamily: z.string().optional(),
    Italic: z.boolean().optional(),
    LineSpace: disaFiniteNumberSchema.optional(),
    Overline: z.boolean().optional(),
    Strikenout: z.boolean().optional(),
    Underline: z.boolean().optional(),
    Width: disaFiniteNumberSchema.optional(),
    Weight: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  Text2D: z.array(z.object({
    ID: z.string().optional(),
    FontDefinition: z.string().optional(),
    FontSize: disaFiniteNumberSchema.optional(),
    Mirror: z.boolean().optional(),
    OriginPoint: disaPointSchema.optional(),
    Rotation: disaFiniteNumberSchema.optional(),
    Text: z.string().optional()
  }).passthrough()).optional(),
  Symbol: z.array(z.object({
    ID: z.string().optional(),
    IsHomogeneous: z.boolean().optional(),
    Name: z.string().optional(),
    Purpose: z.enum(DISA_SYMBOL_PURPOSE_VALUES).optional(),
    SubPart: z.array(z.object({
      Name: z.string().optional(),
      Shapes: z.array(z.string()).optional()
    }).passthrough()).optional(),
    Tolerance: z.array(z.object({
      IsZero: z.boolean().optional(),
      LimitsValue: disaFiniteNumberSchema.optional(),
      ToleranceType: z.enum(DISA_TOLERANCE_TYPE_VALUES).optional()
    }).passthrough()).optional()
  }).passthrough()).optional(),
  SymbolAttribute: z.array(z.object({
    ID: z.string().optional(),
    Depth: disaFiniteNumberSchema.optional(),
    FillColor: z.string().optional(),
    Key: z.string().optional(),
    KeyVisible: z.boolean().optional(),
    Text: z.string().optional(),
    Value: z.string().optional(),
    ValueVisible: z.boolean().optional()
  }).passthrough()).optional(),
  SymbolShape: z.array(z.object({
    ID: z.string().optional(),
    Depth: disaFiniteNumberSchema.optional(),
    FillColor: z.string().optional(),
    FillLineWidth: disaFiniteNumberSchema.optional(),
    FillStyle: z.enum(DISA_FILL_STYLE_VALUES).optional(),
    FillVisible: z.boolean().optional(),
    LineColor: z.string().optional(),
    LineStyle: z.enum(DISA_LINE_STYLE_VALUES).optional(),
    LineVisible: z.boolean().optional(),
    LineWidth: disaFiniteNumberSchema.optional(),
    Mirror: z.boolean().optional(),
    Shape: z.string().optional()
  }).passthrough()).optional(),
  SymbolText: z.array(z.object({
    ID: z.string().optional(),
    Depth: disaFiniteNumberSchema.optional(),
    FillColor: z.string().optional(),
    Text: z.string().optional()
  }).passthrough()).optional(),
  Pin: z.array(z.object({
    ID: z.string().optional(),
    Attribute: z.array(z.string()).optional(),
    Depth: disaFiniteNumberSchema.optional(),
    ElectricalType: z.enum(DISA_ELECTRICAL_TYPE_VALUES).optional(),
    Location: disaPointSchema.optional(),
    PinColor: z.string().optional(),
    PinLength: disaFiniteNumberSchema.optional(),
    PinName: z.string().optional(),
    PinNumber: z.string().optional(),
    PinShape: z.string().optional(),
    PinVisible: z.boolean().optional(),
    Rotation: disaFiniteNumberSchema.optional()
  }).passthrough()).optional()
}).passthrough();

/**
 * 将单个 KiCad Symbol IR 转为 DISA SymbolPackage JSON 对象池。
 *
 * @param symbol 当前符号 IR；KiCad IR 仍是唯一业务真相。
 * @param options 可选转换参数，主要用于收集开发期降级告警。
 * @returns 可直接 `JSON.stringify` 的 DISA SymbolPackage JSON 对象。
 */
export function toDisaSymbolPackageJson(
  symbol: SymbolIR,
  options: DisaSymbolPackageJsonOptions = {}
): DisaSymbolPackageJson {
  const state = createBuildState(options);
  const commonTextShapeIds = symbol.properties.flatMap((property) => convertVisibleProperty(property, state));
  const subParts = symbol.units.map((unit, index) => convertUnit(unit, symbol, commonTextShapeIds, index, state));

  state.symbols.push({
    ID: state.ids.next(),
    IsHomogeneous: false,
    Name: symbol.name,
    Purpose: inferSymbolPurpose(symbol),
    SubPart: subParts,
    Tolerance: [{
      IsZero: true,
      LimitsValue: 1e-8,
      ToleranceType: 'DistanceTolerance'
    }]
  });

  const packageJson = createPackageJson(state);
  validateDisaSymbolPackageJson(packageJson);
  return packageJson;
}

/**
 * 序列化 DISA SymbolPackage JSON，输出严格 JSON 文本且默认保留末尾换行。
 */
export function serializeDisaSymbolPackageJson(
  symbol: SymbolIR,
  options: DisaSymbolPackageSerializeOptions = {}
): string {
  const content = JSON.stringify(toDisaSymbolPackageJson(symbol, options), null, options.space ?? 2);
  return options.trailingNewline === false ? content : `${content}\n`;
}

/**
 * 收集 DISA 对象池结构诊断，供 XML/JSON 导入、导出回读和 Web UI 统一展示。
 *
 * @param packageJson canonical DISA SymbolPackage 对象池。
 * @returns 非抛错诊断列表；`blocking` 表示当前对象池不能安全导入或导出。
 */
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

function createBuildState(options: DisaSymbolPackageJsonOptions): BuildState {
  return {
    ids: new DisaIdFactory(),
    lineSegments: [],
    arcs: [],
    polycurves: [],
    rectangles: [],
    circles: [],
    fonts: [],
    texts: [],
    symbols: [],
    attributes: [],
    shapes: [],
    symbolTexts: [],
    pins: [],
    options: {
      ...options,
      bezierToleranceMm: options.bezierToleranceMm ?? DEFAULT_BEZIER_TOLERANCE_MM
    },
    depth: 1
  };
}

function convertUnit(
  unit: SymbolUnitIR,
  symbol: SymbolIR,
  commonTextShapeIds: readonly string[],
  index: number,
  state: BuildState
): DisaSymbolSubPart {
  const shapes = [
    ...commonTextShapeIds,
    ...unit.graphics.flatMap((graphic) => convertGraphic(graphic, state)),
    ...unit.pins.map((pin) => convertPin(pin, symbol, state))
  ];

  return {
    Name: normalizeSubPartName(unit, index),
    Shapes: shapes
  };
}

function convertGraphic(graphic: GraphicItemIR, state: BuildState): readonly string[] {
  switch (graphic.ast.kind) {
    case 'rectangle':
      return convertRectangle(graphic.ast, state);
    case 'circle':
      return convertCircle(graphic.ast, state);
    case 'polyline':
      return convertPolyline(graphic.ast, state);
    case 'arc':
      return convertArc(graphic.id, graphic.ast, state);
    case 'bezier':
      return convertBezier(graphic.id, graphic.ast, state);
    case 'text':
      return convertVisibleTextGraphic(graphic.ast, state);
  }
}

function convertRectangle(graphic: RectangleAst, state: BuildState): readonly string[] {
  if (!graphic.start || !graphic.end) {
    return [];
  }

  const minX = Math.min(graphic.start.x, graphic.end.x);
  const maxY = Math.max(graphic.start.y, graphic.end.y);
  const rectangleId = state.ids.next();
  state.rectangles.push({
    ID: rectangleId,
    Height: roundMm(Math.abs(graphic.start.y - graphic.end.y)),
    Position: toDisaPoint({ x: minX, y: maxY }),
    Rotation: 0,
    Width: roundMm(Math.abs(graphic.start.x - graphic.end.x))
  });

  return [createSymbolShape(rectangleId, graphic.stroke, graphic.fill, state)];
}

function convertCircle(graphic: CircleAst, state: BuildState): readonly string[] {
  if (!graphic.center || graphic.radius === undefined) {
    return [];
  }

  const circleId = state.ids.next();
  state.circles.push({
    ID: circleId,
    CenterPoint: toDisaPoint(graphic.center),
    Radius: roundMm(Math.max(0, graphic.radius))
  });

  return [createSymbolShape(circleId, graphic.stroke, graphic.fill, state)];
}

function convertPolyline(graphic: PolylineAst, state: BuildState): readonly string[] {
  const geometry = createPolycurveFromPoints(graphic.points, state);
  return geometry ? [createSymbolShape(geometry.id, graphic.stroke, graphic.fill, state)] : [];
}

function convertArc(elementId: string, graphic: ArcAst, state: BuildState): readonly string[] {
  if (!graphic.start || !graphic.mid || !graphic.end) {
    return [];
  }

  const circle = circleFromThreePoints(graphic.start, graphic.mid, graphic.end);
  if (!circle) {
    warn(state, {
      code: 'INVALID_ARC_FLATTENED',
      elementId,
      message: 'DISA Arc2D 需要可构圆的三点弧，当前 KiCad arc 已降级为折线。'
    });
    const geometry = createPolycurveFromPoints([graphic.start, graphic.mid, graphic.end], state);
    return geometry ? [createSymbolShape(geometry.id, graphic.stroke, graphic.fill, state)] : [];
  }

  const arcId = state.ids.next();
  state.arcs.push({
    ID: arcId,
    CenterPoint: toDisaPoint(circle.center),
    EndAngle: roundAngle(Math.atan2(graphic.end.y - circle.center.y, graphic.end.x - circle.center.x)),
    Radius: roundMm(circle.radius),
    StartAngle: roundAngle(Math.atan2(graphic.start.y - circle.center.y, graphic.start.x - circle.center.x))
  });

  const polycurveId = state.ids.next();
  state.polycurves.push({
    ID: polycurveId,
    Curve: [arcId]
  });

  return [createSymbolShape(polycurveId, graphic.stroke, graphic.fill, state)];
}

function convertBezier(elementId: string, graphic: BezierAst, state: BuildState): readonly string[] {
  if (graphic.points.length < 2) {
    return [];
  }

  warn(state, {
    code: 'BEZIER_FLATTENED',
    elementId,
    message: 'DISA SymbolPackage JSON 样例未提供 Bezier 对象，当前 KiCad bezier 已按 0.01mm 容差折线化。'
  });
  const points = flattenBezierPoints(graphic.points, state.options.bezierToleranceMm);
  const geometry = createPolycurveFromPoints(points, state);
  return geometry ? [createSymbolShape(geometry.id, graphic.stroke, graphic.fill, state)] : [];
}

function convertVisibleTextGraphic(graphic: TextAst, state: BuildState): readonly string[] {
  if (!graphic.at || isHiddenText(graphic.effects)) {
    return [];
  }

  return [createSymbolText(graphic.value, graphic.at, graphic.effects, state)];
}

function convertVisibleProperty(property: PropertyIR, state: BuildState): readonly string[] {
  if (!property.at || property.hidden === true || isHiddenText(property.effects)) {
    return [];
  }

  return [createSymbolText(property.value, property.at, property.effects, state)];
}

function createSymbolText(
  value: string,
  at: KicadAt,
  effects: TextEffects | undefined,
  state: BuildState
): string {
  const textId = createText2D(value, at, effects, alignFromTextEffects(effects), state);
  const symbolTextId = state.ids.next();
  state.symbolTexts.push({
    ID: symbolTextId,
    Depth: nextDepth(state),
    FillColor: textColor(effects),
    Text: textId
  });
  return symbolTextId;
}

function convertPin(pin: PinIR, symbol: SymbolIR, state: BuildState): string {
  const location = pin.at ? toDisaPoint(pin.at) : toDisaPoint({ x: 0, y: 0 });
  const rotation = degreesToRadians(pin.at?.rotation ?? 0);
  const pinLength = roundMm(Math.max(0, pin.length ?? 0));
  const nameText = createPinText(pin.name ?? '', pin, symbol, 'name', state);
  const numberText = createPinText(pin.number ?? '', pin, symbol, 'number', state);
  const pinNameAttributeId = createPinAttribute('Pin Name', pin.name ?? '', nameText, isPinNameVisible(pin, symbol), state);
  const pinNumberAttributeId = createPinAttribute('Pin Number', pin.number ?? '', numberText, isPinNumberVisible(pin, symbol), state);
  const pinId = state.ids.next();

  state.pins.push({
    ID: pinId,
    Attribute: [],
    Depth: nextDepth(state),
    ElectricalType: mapElectricalType(pin.electricalType),
    Location: location,
    PinColor: DEFAULT_PIN_COLOR,
    PinLength: pinLength,
    PinName: pinNameAttributeId,
    PinNumber: pinNumberAttributeId,
    PinVisible: pin.hidden !== true,
    Rotation: rotation
  });

  return pinId;
}

function createPinText(
  value: string,
  pin: PinIR,
  symbol: SymbolIR,
  kind: 'name' | 'number',
  state: BuildState
): string {
  const at = pinTextAt(pin, symbol, kind);
  const effects = kind === 'name' ? pin.nameEffects : pin.numberEffects;
  const align = kind === 'name' ? pinNameAlign(pin) : pinNumberAlign(pin);
  return createText2D(value, at, effects, align, state, DEFAULT_PIN_TEXT_SIZE_MM);
}

function createPinAttribute(
  key: 'Pin Name' | 'Pin Number',
  value: string,
  textId: string,
  valueVisible: boolean,
  state: BuildState
): string {
  const attributeId = state.ids.next();
  state.attributes.push({
    ID: attributeId,
    Depth: nextDepth(state),
    FillColor: DEFAULT_TEXT_COLOR,
    Key: key,
    KeyVisible: false,
    Text: textId,
    Value: value,
    ValueVisible: valueVisible
  });
  return attributeId;
}

function createText2D(
  value: string,
  at: KicadAt,
  effects: TextEffects | undefined,
  align: DisaFontAlign,
  state: BuildState,
  fallbackFontSize = DEFAULT_FONT_SIZE_MM
): string {
  const fontId = state.ids.next();
  state.fonts.push({
    ID: fontId,
    Align: align,
    CharSpace: 0,
    FontFamily: effects?.font?.face ?? 'Arial',
    Italic: effects?.font?.italic === true,
    LineSpace: 0,
    Overline: false,
    Strikenout: false,
    Underline: false,
    Width: 0,
    Weight: effects?.font?.bold === true ? 700 : 0
  });

  const textId = state.ids.next();
  state.texts.push({
    ID: textId,
    FontDefinition: fontId,
    FontSize: fontSizeMm(effects, fallbackFontSize),
    Mirror: false,
    OriginPoint: toDisaPoint(at),
    Rotation: degreesToRadians(at.rotation),
    Text: value
  });
  return textId;
}

function createSymbolShape(
  geometryId: string,
  stroke: StrokeStyle | undefined,
  fill: FillStyle | undefined,
  state: BuildState
): string {
  const fillVisible = fillType(fill) !== 'none';
  const shapeId = state.ids.next();
  state.shapes.push({
    ID: shapeId,
    Depth: nextDepth(state),
    FillColor: fillVisible ? colorFromKiCad(fill?.color, DEFAULT_FILL_COLOR) : DEFAULT_FILL_COLOR,
    FillLineWidth: 1,
    FillStyle: fillVisible ? 'Solid' : 'None',
    FillVisible: fillVisible,
    LineColor: colorFromKiCad(stroke?.color, DEFAULT_LINE_COLOR),
    LineStyle: 'Solid',
    LineVisible: stroke?.type !== 'none',
    LineWidth: lineWidthMm(stroke),
    Mirror: false,
    Shape: geometryId
  });
  return shapeId;
}

function createPolycurveFromPoints(points: readonly KicadPoint[], state: BuildState): GeometryRef | undefined {
  if (points.length < 2) {
    return undefined;
  }

  const curveIds: string[] = [];
  for (let index = 1; index < points.length; index += 1) {
    const start = points[index - 1];
    const end = points[index];
    if (!start || !end) {
      continue;
    }

    const segmentId = state.ids.next();
    state.lineSegments.push({
      ID: segmentId,
      EndPoint: toDisaPoint(end),
      StartPoint: toDisaPoint(start)
    });
    curveIds.push(segmentId);
  }

  if (curveIds.length === 0) {
    return undefined;
  }

  const polycurveId = state.ids.next();
  state.polycurves.push({
    ID: polycurveId,
    Curve: curveIds
  });
  return { id: polycurveId, kind: 'curve' };
}

function flattenBezierPoints(points: readonly KicadPoint[], tolerance: number): readonly KicadPoint[] {
  if (points.length < 2) {
    return points;
  }

  const flattened: KicadPoint[] = [points[0]!];
  let index = 1;
  for (; index + 2 < points.length; index += 3) {
    const start = flattened[flattened.length - 1]!;
    const control1 = points[index]!;
    const control2 = points[index + 1]!;
    const end = points[index + 2]!;
    const segmentPoints: KicadPoint[] = [];
    flattenCubicBezier(start, control1, control2, end, tolerance, segmentPoints);
    flattened.push(...segmentPoints);
  }
  for (; index < points.length; index += 1) {
    flattened.push(points[index]!);
  }
  return dedupeAdjacentPoints(flattened);
}

function flattenCubicBezier(
  start: KicadPoint,
  control1: KicadPoint,
  control2: KicadPoint,
  end: KicadPoint,
  tolerance: number,
  output: KicadPoint[],
  depth = 0
): void {
  if (depth >= 12 || cubicBezierFlatness(start, control1, control2, end) <= tolerance) {
    output.push(end);
    return;
  }

  const leftMid1 = midpoint(start, control1);
  const center = midpoint(control1, control2);
  const rightMid1 = midpoint(control2, end);
  const leftMid2 = midpoint(leftMid1, center);
  const rightMid2 = midpoint(center, rightMid1);
  const split = midpoint(leftMid2, rightMid2);

  flattenCubicBezier(start, leftMid1, leftMid2, split, tolerance, output, depth + 1);
  flattenCubicBezier(split, rightMid2, rightMid1, end, tolerance, output, depth + 1);
}

function cubicBezierFlatness(start: KicadPoint, control1: KicadPoint, control2: KicadPoint, end: KicadPoint): number {
  return Math.max(
    pointLineDistance(control1, start, end),
    pointLineDistance(control2, start, end)
  );
}

function pointLineDistance(point: KicadPoint, start: KicadPoint, end: KicadPoint): number {
  const dx = end.x - start.x;
  const dy = end.y - start.y;
  const length = Math.hypot(dx, dy);
  if (length === 0) {
    return Math.hypot(point.x - start.x, point.y - start.y);
  }
  return Math.abs(dy * point.x - dx * point.y + end.x * start.y - end.y * start.x) / length;
}

function midpoint(first: KicadPoint, second: KicadPoint): KicadPoint {
  return {
    x: (first.x + second.x) / 2,
    y: (first.y + second.y) / 2
  };
}

function dedupeAdjacentPoints(points: readonly KicadPoint[]): readonly KicadPoint[] {
  const result: KicadPoint[] = [];
  for (const point of points) {
    const previous = result[result.length - 1];
    if (!previous || previous.x !== point.x || previous.y !== point.y) {
      result.push(point);
    }
  }
  return result;
}

function pinTextAt(pin: PinIR, symbol: SymbolIR, kind: 'name' | 'number'): KicadAt {
  const start = pin.at ?? { x: 0, y: 0, rotation: 0 };
  const length = pin.length ?? 0;
  const end = pinEndPoint(start, length);
  if (kind === 'number') {
    return {
      x: (start.x + end.x) / 2,
      y: (start.y + end.y) / 2,
      rotation: start.rotation
    };
  }

  const direction = normalizeVector({
    x: end.x - start.x,
    y: end.y - start.y
  });
  const offset = Math.max(0, symbol.pinNames?.offset ?? DEFAULT_PIN_NAME_OFFSET_MM);
  return {
    x: end.x + direction.x * offset,
    y: end.y + direction.y * offset,
    rotation: start.rotation
  };
}

function pinEndPoint(at: KicadAt, length: number): KicadPoint {
  const radians = degreesToRadians(at.rotation);
  return {
    x: at.x + Math.cos(radians) * length,
    y: at.y + Math.sin(radians) * length
  };
}

function normalizeVector(vector: KicadPoint): KicadPoint {
  const length = Math.hypot(vector.x, vector.y);
  if (length === 0) {
    return { x: 0, y: 0 };
  }
  return {
    x: vector.x / length,
    y: vector.y / length
  };
}

function pinNameAlign(pin: PinIR): DisaFontAlign {
  const rotation = normalizeDegrees(pin.at?.rotation ?? 0);
  if (rotation === 0) {
    return 'CenterLeft';
  }
  if (rotation === 180) {
    return 'CenterRight';
  }
  if (rotation === 90) {
    return 'BottomCenter';
  }
  if (rotation === 270) {
    return 'TopCenter';
  }
  return 'Center';
}

function pinNumberAlign(pin: PinIR): DisaFontAlign {
  const rotation = normalizeDegrees(pin.at?.rotation ?? 0);
  if (rotation === 90) {
    return 'TopCenter';
  }
  if (rotation === 270) {
    return 'BottomCenter';
  }
  return 'Center';
}

function isPinNameVisible(pin: PinIR, symbol: SymbolIR): boolean {
  return pin.name !== undefined && symbol.pinNames?.hidden !== true && !isHiddenText(pin.nameEffects);
}

function isPinNumberVisible(pin: PinIR, symbol: SymbolIR): boolean {
  return pin.number !== undefined && symbol.pinNumbers?.hidden !== true && !isHiddenText(pin.numberEffects);
}

function mapElectricalType(type: string): DisaElectricalType {
  switch (type) {
    case 'input':
      return 'Input';
    case 'output':
      return 'Output';
    case 'bidirectional':
      return 'Bidirectional';
    case 'tri_state':
      return 'ThreeState';
    case 'passive':
      return 'Passive';
    case 'power_in':
    case 'power_out':
      return 'Power';
    case 'open_collector':
      return 'OpenCollector';
    default:
      return 'Undefined';
  }
}

function inferSymbolPurpose(symbol: SymbolIR): DisaSymbol['Purpose'] {
  const pins = symbol.units.flatMap((unit) => unit.pins);
  if (
    pins.length === 1 &&
    (pins[0]?.electricalType === 'power_in' || pins[0]?.electricalType === 'power_out') &&
    (pins[0]?.length ?? 0) === 0
  ) {
    return 'Netflag';
  }
  return 'Component';
}

function normalizeSubPartName(unit: SymbolUnitIR, index: number): string {
  const suffix = unit.name.match(/_(\d+)_(\d+)$/u);
  if (suffix?.[1] && suffix[1] !== '0') {
    return suffix[1];
  }
  return unit.name || String(index + 1);
}

function createPackageJson(state: BuildState): DisaSymbolPackageJson {
  return {
    ...(state.lineSegments.length > 0 ? { LineSegment2D: state.lineSegments } : {}),
    ...(state.arcs.length > 0 ? { Arc2D: state.arcs } : {}),
    ...(state.polycurves.length > 0 ? { Polycurve2D: state.polycurves } : {}),
    ...(state.rectangles.length > 0 ? { Rectangle: state.rectangles } : {}),
    ...(state.circles.length > 0 ? { Circle2D: state.circles } : {}),
    ...(state.fonts.length > 0 ? { FontDefinition: state.fonts } : {}),
    ...(state.texts.length > 0 ? { Text2D: state.texts } : {}),
    ...(state.symbols.length > 0 ? { Symbol: state.symbols } : {}),
    ...(state.attributes.length > 0 ? { SymbolAttribute: state.attributes } : {}),
    ...(state.shapes.length > 0 ? { SymbolShape: state.shapes } : {}),
    ...(state.symbolTexts.length > 0 ? { SymbolText: state.symbolTexts } : {}),
    ...(state.pins.length > 0 ? { Pin: state.pins } : {})
  };
}

function circleFromThreePoints(start: KicadPoint, mid: KicadPoint, end: KicadPoint): CircleGeometry | undefined {
  const determinant =
    2 *
    (start.x * (mid.y - end.y) +
      mid.x * (end.y - start.y) +
      end.x * (start.y - mid.y));
  if (Math.abs(determinant) < 1e-9) {
    return undefined;
  }

  const startSquare = start.x * start.x + start.y * start.y;
  const midSquare = mid.x * mid.x + mid.y * mid.y;
  const endSquare = end.x * end.x + end.y * end.y;
  const x =
    (startSquare * (mid.y - end.y) +
      midSquare * (end.y - start.y) +
      endSquare * (start.y - mid.y)) /
    determinant;
  const y =
    (startSquare * (end.x - mid.x) +
      midSquare * (start.x - end.x) +
      endSquare * (mid.x - start.x)) /
    determinant;

  return {
    center: { x, y },
    radius: Math.hypot(start.x - x, start.y - y)
  };
}

function fillType(fill: FillStyle | undefined): string {
  return fill?.type ?? 'none';
}

function textColor(effects: TextEffects | undefined): string {
  return colorFromKiCad(undefined, effects?.hidden === true ? DEFAULT_FILL_COLOR : DEFAULT_TEXT_COLOR);
}

function colorFromKiCad(color: readonly number[] | undefined, fallback: string): string {
  if (!color || color.length < 3) {
    return fallback;
  }

  const [red = 0, green = 0, blue = 0] = color;
  const alpha = color[3] === undefined ? 255 : color[3] > 1 ? color[3] : color[3] * 255;
  return [red, green, blue, alpha]
    .map((value) => clamp(Math.round(value), 0, 255).toString(16).padStart(2, '0').toUpperCase())
    .join('');
}

function lineWidthMm(stroke: StrokeStyle | undefined): number {
  if (stroke?.type === 'none') {
    return 0;
  }
  return roundMm(stroke?.width && stroke.width > 0 ? stroke.width : DEFAULT_LINE_WIDTH_MM);
}

function fontSizeMm(effects: TextEffects | undefined, fallback: number): number {
  const size = effects?.font?.size?.y ?? effects?.font?.size?.x ?? fallback;
  return roundMm(size > 0 ? size : fallback);
}

function alignFromTextEffects(effects: TextEffects | undefined): DisaFontAlign {
  const justify = effects?.justify ?? [];
  const hasLeft = justify.includes('left');
  const hasRight = justify.includes('right');
  const hasTop = justify.includes('top');
  const hasBottom = justify.includes('bottom');

  if (hasBottom && hasLeft) {
    return 'BottomLeft';
  }
  if (hasTop) {
    return 'TopCenter';
  }
  if (hasBottom) {
    return 'BottomCenter';
  }
  if (hasLeft) {
    return 'CenterLeft';
  }
  if (hasRight) {
    return 'CenterRight';
  }
  return 'Center';
}

function isHiddenText(effects: TextEffects | undefined): boolean {
  return effects?.hidden === true;
}

function nextDepth(state: BuildState): number {
  const value = state.depth;
  state.depth += 1;
  return value;
}

function warn(state: BuildState, warning: DisaSymbolPackageWarning): void {
  state.options.onWarning?.(warning);
}

function toDisaPoint(point: KicadPoint): DisaPoint2D {
  return {
    X: roundMm(point.x),
    Y: roundMm(point.y)
  };
}

function roundMm(value: number): number {
  return roundFinite(value, 4);
}

function roundAngle(value: number): number {
  const normalized = Object.is(value, -0) ? 0 : value;
  return roundFinite(normalized, 12);
}

function degreesToRadians(degrees: number): number {
  return roundAngle((degrees * Math.PI) / 180);
}

function normalizeDegrees(degrees: number): number {
  const rounded = Math.round(degrees);
  return ((rounded % 360) + 360) % 360;
}

function roundFinite(value: number, digits: number): number {
  if (!Number.isFinite(value)) {
    throw new Error(`DISA SymbolPackage 导出遇到非有限数值：${String(value)}`);
  }
  const rounded = Number(value.toFixed(digits));
  return Object.is(rounded, -0) ? 0 : rounded;
}

function clamp(value: number, min: number, max: number): number {
  return Math.max(min, Math.min(max, value));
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

function disaSchemaIssueCode(issue: z.core.$ZodIssue): DisaSymbolPackageDiagnosticCode {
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

function validateRootKeys(packageJson: DisaSymbolPackageJson): void {
  const allowed = new Set<string>(DISA_SYMBOL_PACKAGE_ROOT_KEYS);
  const unknownKeys = Object.keys(packageJson).filter((key) => !allowed.has(key));
  if (unknownKeys.length > 0) {
    throw new Error(`DISA SymbolPackage 包含未知根对象：${unknownKeys.join(', ')}`);
  }
}

function registerId(allIds: Set<string>, id: string): void {
  if (allIds.has(id)) {
    throw new Error(`DISA SymbolPackage ID 重复：${id}`);
  }
  allIds.add(id);
}

function assertRef(knownIds: ReadonlySet<string>, id: string, path: string): void {
  if (!knownIds.has(id)) {
    throw new Error(`DISA SymbolPackage 引用悬空：${path} -> ${id}`);
  }
}

function assertRefs(knownIds: ReadonlySet<string>, ids: readonly string[], path: string): void {
  for (const id of ids) {
    assertRef(knownIds, id, path);
  }
}

class DisaIdFactory {
  private value = 1;

  next(): string {
    const id = `g${this.value}`;
    this.value += 1;
    return id;
  }
}
