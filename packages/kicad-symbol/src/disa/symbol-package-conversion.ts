import type {
  ArcAst,
  BezierAst,
  CircleAst,
  FillStyle,
  GraphicItemIR,
  KicadAt,
  PinIR,
  PolylineAst,
  PropertyIR,
  RectangleAst,
  StrokeStyle,
  SymbolIR,
  SymbolUnitIR,
  TextAst,
  TextEffects
} from '../index.js';
import { validateDisaSymbolPackageJson } from './symbol-package-diagnostics.js';
import type {
  DisaFontAlign,
  DisaSymbolSubPart,
  DisaSymbolPackageJson,
  DisaSymbolPackageJsonOptions,
  DisaSymbolPackageSerializeOptions
} from './symbol-package-types.js';
import {
  DEFAULT_FILL_COLOR,
  DEFAULT_FONT_SIZE_MM,
  DEFAULT_LINE_COLOR,
  DEFAULT_LINE_WIDTH_MM,
  DEFAULT_PIN_COLOR,
  DEFAULT_PIN_NAME_OFFSET_MM,
  DEFAULT_PIN_TEXT_SIZE_MM,
  DEFAULT_TEXT_COLOR,
  alignFromTextEffects,
  colorFromKiCad,
  createBuildState,
  createPackageJson,
  degreesToRadians,
  fillType,
  fontSizeMm,
  inferSymbolPurpose,
  isHiddenText,
  isPinNameVisible,
  isPinNumberVisible,
  lineWidthMm,
  mapElectricalType,
  nextDepth,
  normalizeSubPartName,
  pinNameAlign,
  pinNumberAlign,
  pinTextAt,
  roundAngle,
  roundMm,
  textColor,
  toDisaPoint,
  warn,
  type BuildState
} from './symbol-package-conversion-state.js';
import {
  circleFromThreePoints,
  createPolycurveFromPoints,
  flattenBezierPoints
} from './symbol-package-conversion-geometry.js';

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
    KicadSymbolIr: encodeURIComponent(JSON.stringify(symbol)),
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
