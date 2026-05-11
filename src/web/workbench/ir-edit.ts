import type {
  EditableSymbolElementPatch,
  EditableSymbolElementRef,
  GraphicItemIR,
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint,
  PinIR,
  PropertyIR,
  SchematicIR,
  SchematicSymbolInstanceIR,
  SymbolIR,
  SymbolLibraryIR,
  SymbolUnitIR
} from '../../kicad/index.js';

export type WebEditableSchematicElementKind =
  | 'symbol-instance'
  | 'property'
  | 'wire'
  | 'bus'
  | 'bus-entry'
  | 'label'
  | 'global-label'
  | 'hierarchical-label'
  | 'junction'
  | 'no-connect';

export interface WebEditableSchematicElementRef {
  readonly kind: WebEditableSchematicElementKind;
  readonly id: string;
}

export interface WebEditableSchematicElementPatch {
  readonly value?: string;
  readonly at?: KicadAt;
  readonly points?: readonly KicadPoint[];
  readonly pointIndex?: number;
  readonly point?: KicadPoint;
}

export type WebSchematicEditCommand =
  | {
      readonly type: 'translate';
      readonly ref: WebEditableSchematicElementRef;
      readonly deltaMm: KicadPoint;
      readonly pointIndex?: number;
    }
  | {
      readonly type: 'update';
      readonly ref: WebEditableSchematicElementRef;
      readonly patch: WebEditableSchematicElementPatch;
    };

export interface WebSchematicEditDiagnostic {
  readonly severity: 'error';
  readonly code: 'target-not-found' | 'invalid-delta' | 'invalid-point' | 'point-index-out-of-range' | 'unsupported-patch';
  readonly message: string;
  readonly ref?: WebEditableSchematicElementRef;
}

export class WebSchematicEditError extends Error {
  readonly diagnostics: readonly WebSchematicEditDiagnostic[];

  constructor(message: string, diagnostics: readonly WebSchematicEditDiagnostic[]) {
    super(message);
    this.name = 'SchematicEditError';
    this.diagnostics = diagnostics;
  }
}

export function translateSymbolElementIR(
  ir: SymbolLibraryIR,
  ref: EditableSymbolElementRef,
  deltaMm: KicadPoint
): SymbolLibraryIR {
  const delta = roundPoint(deltaMm);
  if (delta.x === 0 && delta.y === 0) {
    return ir;
  }

  return withOptional({
    version: ir.version,
    generator: ir.generator,
    generatorVersion: ir.generatorVersion,
    symbols: ir.symbols.map((symbol) => translateSymbolIR(symbol, ref, delta))
  });
}

export function updateSymbolElementIR(
  ir: SymbolLibraryIR,
  ref: EditableSymbolElementRef,
  patch: EditableSymbolElementPatch
): SymbolLibraryIR {
  return withOptional({
    version: ir.version,
    generator: ir.generator,
    generatorVersion: ir.generatorVersion,
    symbols: ir.symbols.map((symbol) => updateSymbolIR(symbol, ref, patch))
  });
}

export function applySchematicEditCommand(ir: SchematicIR, command: WebSchematicEditCommand): SchematicIR {
  const diagnostics = collectSchematicEditDiagnostics(ir, command);
  if (diagnostics.length > 0) {
    throw new WebSchematicEditError('原理图编辑命令被阻断。', diagnostics);
  }

  return command.type === 'translate'
    ? translateSchematicElementIRUnchecked(ir, command.ref, command.deltaMm, command.pointIndex)
    : updateSchematicElementIRUnchecked(ir, command.ref, command.patch);
}

function collectSchematicEditDiagnostics(
  ir: SchematicIR,
  command: WebSchematicEditCommand
): readonly WebSchematicEditDiagnostic[] {
  const diagnostics: WebSchematicEditDiagnostic[] = [];
  const target = findSchematicTarget(ir, command.ref);
  if (!target) {
    diagnostics.push(createDiagnostic('target-not-found', `未找到可编辑原理图元素：${command.ref.id}`, command.ref));
    return diagnostics;
  }

  if (command.type === 'translate') {
    if (!isFinitePoint(command.deltaMm)) {
      diagnostics.push(createDiagnostic('invalid-delta', '平移增量必须是有限 mm 坐标。', command.ref));
    }
    if ((command.ref.kind === 'wire' || command.ref.kind === 'bus') && command.pointIndex !== undefined) {
      validatePointIndex(getPolylinePoints(target), command.pointIndex, diagnostics, command.ref);
    }
    return diagnostics;
  }

  if (!patchHasSupportedField(command.ref.kind, command.patch)) {
    diagnostics.push(createDiagnostic('unsupported-patch', `当前补丁字段不适用于 ${command.ref.kind}。`, command.ref));
  }
  if (command.patch.at && !isFiniteAt(command.patch.at)) {
    diagnostics.push(createDiagnostic('invalid-point', 'at 坐标必须包含有限 x/y/rotation。', command.ref));
  }
  if (command.patch.point && !isFinitePoint(command.patch.point)) {
    diagnostics.push(createDiagnostic('invalid-point', '端点坐标必须是有限 mm 坐标。', command.ref));
  }
  if (command.patch.points && !command.patch.points.every(isFinitePoint)) {
    diagnostics.push(createDiagnostic('invalid-point', '点列中存在非有限坐标。', command.ref));
  }
  if ((command.ref.kind === 'wire' || command.ref.kind === 'bus') && command.patch.pointIndex !== undefined) {
    validatePointIndex(getPolylinePoints(target), command.patch.pointIndex, diagnostics, command.ref);
  }
  return diagnostics;
}

function updateSymbolIR(symbol: SymbolIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): SymbolIR {
  return withOptional({
    ...symbol,
    properties: symbol.properties.map((property) => updateSymbolPropertyIR(property, ref, patch)),
    units: symbol.units.map((unit) => updateUnitIR(unit, ref, patch))
  });
}

function updateSymbolPropertyIR(property: PropertyIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): PropertyIR {
  return ref.kind === 'property' && ref.id === property.id && patch.value !== undefined
    ? { ...property, value: patch.value }
    : property;
}

function updateUnitIR(unit: SymbolUnitIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): SymbolUnitIR {
  return {
    ...unit,
    graphics: unit.graphics.map((graphic) => updateGraphicIR(graphic, ref, patch)),
    pins: unit.pins.map((pin) => updatePinIR(pin, ref, patch))
  };
}

function updateGraphicIR(graphic: GraphicItemIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): GraphicItemIR {
  if (ref.kind !== 'graphic' || ref.id !== graphic.id) {
    return graphic;
  }
  return {
    ...graphic,
    ast: updateGraphicAst(graphic.ast, patch)
  };
}

function updateGraphicAst(ast: KicadGraphicItemAst, patch: EditableSymbolElementPatch): KicadGraphicItemAst {
  const stroke = patch.strokeWidth === undefined || !Number.isFinite(patch.strokeWidth)
    ? ast.stroke
    : { ...(ast.stroke ?? { unknownEntries: [] }), width: Math.max(0, roundCoordinate(patch.strokeWidth)) };
  return ast.kind === 'text'
    ? withOptional({ ...ast, value: patch.value ?? ast.value, stroke })
    : withOptional({ ...ast, stroke });
}

function updatePinIR(pin: PinIR, ref: EditableSymbolElementRef, patch: EditableSymbolElementPatch): PinIR {
  if (ref.kind !== 'pin' || ref.id !== pin.id) {
    return pin;
  }
  return withOptional({
    ...pin,
    electricalType: patch.electricalType ?? pin.electricalType,
    graphicStyle: patch.graphicStyle ?? pin.graphicStyle,
    length: patch.pinLength !== undefined && Number.isFinite(patch.pinLength)
      ? Math.max(0, roundCoordinate(patch.pinLength))
      : pin.length,
    hidden: patch.hidden ?? pin.hidden,
    name: patch.pinName ?? pin.name,
    number: patch.pinNumber ?? pin.number
  });
}

function translateSymbolIR(symbol: SymbolIR, ref: EditableSymbolElementRef, delta: KicadPoint): SymbolIR {
  return withOptional({
    ...symbol,
    properties: symbol.properties.map((property) => ref.kind === 'property' && ref.id === property.id && property.at
      ? withOptional({ ...property, at: translateAt(property.at, delta) })
      : property),
    units: symbol.units.map((unit) => ({
      ...unit,
      graphics: unit.graphics.map((graphic) => ref.kind === 'graphic' && ref.id === graphic.id
        ? { ...graphic, ast: translateGraphicAst(graphic.ast, delta) }
        : graphic),
      pins: unit.pins.map((pin) => ref.kind === 'pin' && ref.id === pin.id && pin.at
        ? withOptional({ ...pin, at: translateAt(pin.at, delta) })
        : pin)
    }))
  });
}

function translateGraphicAst(ast: KicadGraphicItemAst, delta: KicadPoint): KicadGraphicItemAst {
  switch (ast.kind) {
    case 'rectangle':
      return withOptional({ ...ast, start: translateOptionalPoint(ast.start, delta), end: translateOptionalPoint(ast.end, delta) });
    case 'polyline':
    case 'bezier':
      return { ...ast, points: ast.points.map((point) => translatePoint(point, delta)) };
    case 'circle':
      return withOptional({ ...ast, center: translateOptionalPoint(ast.center, delta) });
    case 'arc':
      return withOptional({
        ...ast,
        start: translateOptionalPoint(ast.start, delta),
        mid: translateOptionalPoint(ast.mid, delta),
        end: translateOptionalPoint(ast.end, delta)
      });
    case 'text':
      return withOptional({ ...ast, at: ast.at ? translateAt(ast.at, delta) : undefined });
  }
}

function translateSchematicElementIRUnchecked(
  ir: SchematicIR,
  ref: WebEditableSchematicElementRef,
  deltaMm: KicadPoint,
  pointIndex: number | undefined
): SchematicIR {
  const delta = roundPoint(deltaMm);
  if (delta.x === 0 && delta.y === 0) {
    return ir;
  }
  return {
    ...ir,
    symbols: ir.symbols.map((symbol) => ref.kind === 'symbol-instance' && symbol.id === ref.id
      ? withOptional({ ...symbol, at: translateOptionalAt(symbol.at, delta) })
      : symbol),
    wires: ir.wires.map((wire) => ref.kind === 'wire' && wire.id === ref.id ? { ...wire, points: translatePoints(wire.points, delta, pointIndex) } : wire),
    buses: ir.buses.map((bus) => ref.kind === 'bus' && bus.id === ref.id ? { ...bus, points: translatePoints(bus.points, delta, pointIndex) } : bus),
    busEntries: ir.busEntries.map((entry) => ref.kind === 'bus-entry' && entry.id === ref.id ? withOptional({ ...entry, at: translateOptionalAt(entry.at, delta) }) : entry),
    junctions: ir.junctions.map((junction) => ref.kind === 'junction' && junction.id === ref.id ? withOptional({ ...junction, at: translateOptionalAt(junction.at, delta) }) : junction),
    noConnects: ir.noConnects.map((noConnect) => ref.kind === 'no-connect' && noConnect.id === ref.id ? withOptional({ ...noConnect, at: translateOptionalAt(noConnect.at, delta) }) : noConnect),
    labels: ir.labels.map((label) => ref.kind === 'label' && label.id === ref.id ? withOptional({ ...label, at: translateOptionalAt(label.at, delta) }) : label),
    globalLabels: ir.globalLabels.map((label) => ref.kind === 'global-label' && label.id === ref.id ? withOptional({ ...label, at: translateOptionalAt(label.at, delta) }) : label),
    hierarchicalLabels: ir.hierarchicalLabels.map((label) => ref.kind === 'hierarchical-label' && label.id === ref.id ? withOptional({ ...label, at: translateOptionalAt(label.at, delta) }) : label)
  };
}

function updateSchematicElementIRUnchecked(
  ir: SchematicIR,
  ref: WebEditableSchematicElementRef,
  patch: WebEditableSchematicElementPatch
): SchematicIR {
  return {
    ...ir,
    symbols: ir.symbols.map((symbol) => updateSchematicSymbolInstanceIR(symbol, ref, patch)),
    wires: ir.wires.map((wire) => ref.kind === 'wire' && wire.id === ref.id ? { ...wire, points: updatePolylinePoints(wire.points, patch) } : wire),
    buses: ir.buses.map((bus) => ref.kind === 'bus' && bus.id === ref.id ? { ...bus, points: updatePolylinePoints(bus.points, patch) } : bus),
    busEntries: ir.busEntries.map((entry) => ref.kind === 'bus-entry' && entry.id === ref.id ? withOptional({ ...entry, at: patch.at ? roundAt(patch.at) : entry.at }) : entry),
    junctions: ir.junctions.map((junction) => ref.kind === 'junction' && junction.id === ref.id ? withOptional({ ...junction, at: patch.at ? roundAt(patch.at) : junction.at }) : junction),
    noConnects: ir.noConnects.map((noConnect) => ref.kind === 'no-connect' && noConnect.id === ref.id ? withOptional({ ...noConnect, at: patch.at ? roundAt(patch.at) : noConnect.at }) : noConnect),
    labels: ir.labels.map((label) => ref.kind === 'label' && label.id === ref.id ? withOptional({ ...label, text: patch.value ?? label.text, at: patch.at ? roundAt(patch.at) : label.at }) : label),
    globalLabels: ir.globalLabels.map((label) => ref.kind === 'global-label' && label.id === ref.id ? withOptional({ ...label, text: patch.value ?? label.text, at: patch.at ? roundAt(patch.at) : label.at }) : label),
    hierarchicalLabels: ir.hierarchicalLabels.map((label) => ref.kind === 'hierarchical-label' && label.id === ref.id ? withOptional({ ...label, text: patch.value ?? label.text, at: patch.at ? roundAt(patch.at) : label.at }) : label)
  };
}

function updateSchematicSymbolInstanceIR(
  symbol: SchematicSymbolInstanceIR,
  ref: WebEditableSchematicElementRef,
  patch: WebEditableSchematicElementPatch
): SchematicSymbolInstanceIR {
  if (ref.kind === 'symbol-instance' && symbol.id === ref.id) {
    return withOptional({ ...symbol, at: patch.at ? roundAt(patch.at) : symbol.at });
  }
  return {
    ...symbol,
    properties: symbol.properties.map((property) => ref.kind === 'property' && property.id === ref.id
      ? withOptional({ ...property, value: patch.value ?? property.value, at: patch.at ? roundAt(patch.at) : property.at })
      : property)
  };
}

function findSchematicTarget(ir: SchematicIR, ref: WebEditableSchematicElementRef): unknown {
  switch (ref.kind) {
    case 'symbol-instance':
      return ir.symbols.find((symbol) => symbol.id === ref.id);
    case 'property':
      return ir.symbols.flatMap((symbol) => symbol.properties).find((property) => property.id === ref.id);
    case 'wire':
      return ir.wires.find((wire) => wire.id === ref.id);
    case 'bus':
      return ir.buses.find((bus) => bus.id === ref.id);
    case 'bus-entry':
      return ir.busEntries.find((entry) => entry.id === ref.id);
    case 'label':
      return ir.labels.find((label) => label.id === ref.id);
    case 'global-label':
      return ir.globalLabels.find((label) => label.id === ref.id);
    case 'hierarchical-label':
      return ir.hierarchicalLabels.find((label) => label.id === ref.id);
    case 'junction':
      return ir.junctions.find((junction) => junction.id === ref.id);
    case 'no-connect':
      return ir.noConnects.find((noConnect) => noConnect.id === ref.id);
  }
}

function patchHasSupportedField(kind: WebEditableSchematicElementKind, patch: WebEditableSchematicElementPatch): boolean {
  switch (kind) {
    case 'symbol-instance':
    case 'bus-entry':
    case 'junction':
    case 'no-connect':
      return patch.at !== undefined;
    case 'property':
      return patch.value !== undefined || patch.at !== undefined;
    case 'wire':
    case 'bus':
      return patch.points !== undefined || (patch.pointIndex !== undefined && patch.point !== undefined);
    case 'label':
    case 'global-label':
    case 'hierarchical-label':
      return patch.value !== undefined || patch.at !== undefined;
  }
}

function updatePolylinePoints(points: readonly KicadPoint[], patch: WebEditableSchematicElementPatch): readonly KicadPoint[] {
  if (patch.points) {
    return patch.points.map(roundPoint);
  }
  if (patch.pointIndex !== undefined && patch.point) {
    return points.map((point, index) => index === patch.pointIndex ? roundPoint(patch.point!) : point);
  }
  return points;
}

function translatePoints(points: readonly KicadPoint[], delta: KicadPoint, pointIndex: number | undefined): readonly KicadPoint[] {
  return points.map((point, index) => pointIndex === undefined || pointIndex === index ? translatePoint(point, delta) : point);
}

function translateOptionalAt(at: KicadAt | undefined, delta: KicadPoint): KicadAt | undefined {
  return at ? translateAt(at, delta) : undefined;
}

function translateAt(at: KicadAt, delta: KicadPoint): KicadAt {
  return {
    ...at,
    ...translatePoint(at, delta)
  };
}

function translateOptionalPoint(point: KicadPoint | undefined, delta: KicadPoint): KicadPoint | undefined {
  return point ? translatePoint(point, delta) : undefined;
}

function translatePoint(point: KicadPoint, delta: KicadPoint): KicadPoint {
  return {
    x: roundCoordinate(point.x + delta.x),
    y: roundCoordinate(point.y + delta.y)
  };
}

function roundAt(at: KicadAt): KicadAt {
  return {
    x: roundCoordinate(at.x),
    y: roundCoordinate(at.y),
    rotation: roundCoordinate(at.rotation)
  };
}

function roundPoint(point: KicadPoint): KicadPoint {
  return {
    x: roundCoordinate(point.x),
    y: roundCoordinate(point.y)
  };
}

function roundCoordinate(value: number): number {
  const rounded = Number(value.toFixed(4));
  return Object.is(rounded, -0) ? 0 : rounded;
}

function isFinitePoint(point: KicadPoint): boolean {
  return Number.isFinite(point.x) && Number.isFinite(point.y);
}

function isFiniteAt(at: KicadAt): boolean {
  return isFinitePoint(at) && Number.isFinite(at.rotation);
}

function getPolylinePoints(target: unknown): readonly KicadPoint[] {
  return target && typeof target === 'object' && 'points' in target && Array.isArray(target.points)
    ? target.points
    : [];
}

function validatePointIndex(
  points: readonly KicadPoint[],
  pointIndex: number,
  diagnostics: WebSchematicEditDiagnostic[],
  ref: WebEditableSchematicElementRef
): void {
  if (!Number.isInteger(pointIndex) || pointIndex < 0 || pointIndex >= points.length) {
    diagnostics.push(createDiagnostic('point-index-out-of-range', `点索引 ${pointIndex} 超出当前点列范围。`, ref));
  }
}

function createDiagnostic(
  code: WebSchematicEditDiagnostic['code'],
  message: string,
  ref?: WebEditableSchematicElementRef
): WebSchematicEditDiagnostic {
  return withOptional({
    severity: 'error' as const,
    code,
    message,
    ref
  });
}

function withOptional(value: Record<string, unknown>): any {
  return Object.fromEntries(Object.entries(value).filter(([, entry]) => entry !== undefined));
}
