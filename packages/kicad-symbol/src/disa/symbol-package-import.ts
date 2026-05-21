import type {
  FillStyle,
  GraphicItemIR,
  PinIR,
  StrokeStyle,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR,
  TextEffects
} from '../index.js';
import {
  collectDisaSymbolPackageDiagnostics,
  type DisaArc2D,
  type DisaCircle2D,
  type DisaElectricalType,
  type DisaFontAlign,
  type DisaLineSegment2D,
  type DisaPin,
  type DisaPoint2D,
  type DisaPolycurve2D,
  type DisaSymbol,
  type DisaSymbolAttribute,
  type DisaSymbolPackageDiagnostic,
  type DisaSymbolPackageJson,
  type DisaSymbolShape,
  type DisaText2D
} from './symbol-package.js';
import {
  attributeValue,
  createArcGraphic,
  createCircleGraphic,
  createDanglingDiagnostic,
  createObjectIndex,
  createPolylineGraphic,
  createRectangleGraphic,
  createTextGraphic,
  effectsFromAttribute,
  effectsFromText,
  fillFromShape,
  mapElectricalType,
  midAngle,
  pointFromDisa,
  pointOnArc,
  pointsFromLineSegments,
  radiansToDegrees,
  resolveAttribute,
  strokeFromShape,
  type DisaObjectIndex
} from './symbol-package-import-primitives.js';

export interface DisaSymbolLibraryImportResult {
  readonly library: SymbolLibraryIR;
  readonly diagnostics: readonly DisaSymbolPackageDiagnostic[];
}

export interface DisaSymbolImportResult {
  readonly symbol?: SymbolIR;
  readonly diagnostics: readonly DisaSymbolPackageDiagnostic[];
}

type RenderableConversion =
  | { readonly kind: 'graphic'; readonly item: GraphicItemIR }
  | { readonly kind: 'pin'; readonly item: PinIR };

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
    const result = toSymbolIRFromDisaSymbolWithIndex(symbol, index);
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
  return toSymbolIRFromDisaSymbolWithIndex(symbol, createObjectIndex(packageJson));
}

function toSymbolIRFromDisaSymbolWithIndex(
  symbol: DisaSymbol,
  index: DisaObjectIndex
): DisaSymbolImportResult {
  const diagnostics: DisaSymbolPackageDiagnostic[] = [];
  const preservedSymbol = parseKicadSymbolIrExtension(symbol, diagnostics);
  if (preservedSymbol) {
    return { symbol: preservedSymbol, diagnostics };
  }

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

function parseKicadSymbolIrExtension(
  symbol: DisaSymbol,
  diagnostics: DisaSymbolPackageDiagnostic[]
): SymbolIR | undefined {
  if (!symbol.KicadSymbolIr) {
    return undefined;
  }

  try {
    return JSON.parse(decodeURIComponent(symbol.KicadSymbolIr)) as SymbolIR;
  } catch (error) {
    diagnostics.push({
      severity: 'warning',
      code: 'INVALID_JSON',
      elementId: symbol.ID,
      path: `Symbol(${symbol.ID}).KicadSymbolIr`,
      message: `DISA Symbol KiCad IR 扩展解析失败，已回退到 canonical 对象池导入：${error instanceof Error ? error.message : String(error)}`
    });
    return undefined;
  }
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
