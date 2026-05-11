import type { SExprAtom, SExprList, SExprNode } from '@kicad-interop/sexpr';
import type { KicadAt, KicadPoint } from '@kicad-interop/core';
import { directChildLists, firstChildList, withOptional } from '@kicad-interop/core';
import { toSchematicIR } from './schematic-ir.js';
import { parseKicadSchematicCst } from './schematic-parser.js';
import type {
  KicadSchematic,
  SchematicBusEntryIR,
  SchematicBusIR,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicJunctionIR,
  SchematicLabelIR,
  SchematicNoConnectIR,
  SchematicSymbolInstanceIR,
  SchematicWireIR
} from './schematic-types.js';
import type { PropertyIR } from '@kicad-interop/symbol';

export type EditableSchematicElementKind =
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

export interface EditableSchematicElementRef {
  readonly kind: EditableSchematicElementKind;
  readonly id: string;
}

export interface SchematicTranslateOptions {
  readonly pointIndex?: number;
}

export interface EditableSchematicElementPatch {
  readonly value?: string;
  readonly at?: KicadAt;
  readonly points?: readonly KicadPoint[];
  readonly pointIndex?: number;
  readonly point?: KicadPoint;
}

export type SchematicEditCommand =
  | {
      readonly type: 'translate';
      readonly ref: EditableSchematicElementRef;
      readonly deltaMm: KicadPoint;
      readonly pointIndex?: number;
    }
  | {
      readonly type: 'update';
      readonly ref: EditableSchematicElementRef;
      readonly patch: EditableSchematicElementPatch;
    };

export type SchematicEditDiagnosticCode =
  | 'unsupported-ref-kind'
  | 'unsupported-patch'
  | 'target-not-found'
  | 'invalid-delta'
  | 'invalid-point'
  | 'point-index-out-of-range'
  | 'missing-position'
  | 'materialization-structure-mismatch'
  | 'materialization-target-not-found';

export interface SchematicEditDiagnostic {
  readonly severity: 'error' | 'warning';
  readonly code: SchematicEditDiagnosticCode;
  readonly message: string;
  readonly ref?: EditableSchematicElementRef;
}

export class SchematicEditError extends Error {
  readonly diagnostics: readonly SchematicEditDiagnostic[];

  constructor(message: string, diagnostics: readonly SchematicEditDiagnostic[]) {
    super(message);
    this.name = 'SchematicEditError';
    this.diagnostics = diagnostics;
  }
}

type SchematicPolylineIR = SchematicWireIR | SchematicBusIR;
type SchematicLabelLikeIR = SchematicLabelIR | SchematicGlobalLabelIR | SchematicHierarchicalLabelIR;
type SchematicPointNodeIR = SchematicBusEntryIR | SchematicJunctionIR | SchematicNoConnectIR;

const SUPPORTED_REF_KINDS = new Set<EditableSchematicElementKind>([
  'symbol-instance',
  'property',
  'wire',
  'bus',
  'bus-entry',
  'label',
  'global-label',
  'hierarchical-label',
  'junction',
  'no-connect'
]);

const POSITION_REF_KINDS = new Set<EditableSchematicElementKind>([
  'symbol-instance',
  'property',
  'bus-entry',
  'label',
  'global-label',
  'hierarchical-label',
  'junction',
  'no-connect'
]);

/**
 * 判断诊断是否会阻断编辑或导出。
 */
export function isBlockingSchematicDiagnostic(diagnostic: SchematicEditDiagnostic): boolean {
  return diagnostic.severity === 'error';
}

/**
 * 收集编辑命令的阻断诊断，供 UI 在应用命令前给出明确原因。
 */
export function collectSchematicEditDiagnostics(
  ir: SchematicIR,
  command: SchematicEditCommand
): readonly SchematicEditDiagnostic[] {
  const diagnostics: SchematicEditDiagnostic[] = [];
  const ref = command.ref;

  if (!isSupportedRefKind(ref.kind)) {
    diagnostics.push(createDiagnostic(
      'unsupported-ref-kind',
      `不支持编辑 ${ref.kind}，该操作无法安全物化为 .kicad_sch。`,
      ref
    ));
    return diagnostics;
  }

  const target = findEditableTarget(ir, ref);
  if (!target) {
    diagnostics.push(createDiagnostic('target-not-found', `未找到可编辑原理图元素：${ref.id}`, ref));
    return diagnostics;
  }

  if (command.type === 'translate') {
    if (!isFinitePoint(command.deltaMm)) {
      diagnostics.push(createDiagnostic('invalid-delta', '平移增量必须是有限 mm 坐标。', ref));
    }
    if (isPolylineRef(ref) && command.pointIndex !== undefined) {
      validatePointIndex(getPolylinePoints(target), command.pointIndex, diagnostics, ref);
    }
    if (POSITION_REF_KINDS.has(ref.kind) && !targetHasAt(target)) {
      diagnostics.push(createDiagnostic('missing-position', '目标元素缺少 KiCad at 坐标，无法平移。', ref));
    }
    return diagnostics;
  }

  const patch = command.patch;
  if (!patchHasSupportedField(ref.kind, patch)) {
    diagnostics.push(createDiagnostic('unsupported-patch', `当前补丁字段不适用于 ${ref.kind}。`, ref));
  }
  if (patch.at && !isFiniteAt(patch.at)) {
    diagnostics.push(createDiagnostic('invalid-point', 'at 坐标必须包含有限 x/y/rotation。', ref));
  }
  if (patch.point && !isFinitePoint(patch.point)) {
    diagnostics.push(createDiagnostic('invalid-point', '端点坐标必须是有限 mm 坐标。', ref));
  }
  if (patch.points && !patch.points.every(isFinitePoint)) {
    diagnostics.push(createDiagnostic('invalid-point', '点列中存在非有限坐标。', ref));
  }
  if (isPolylineRef(ref) && patch.pointIndex !== undefined) {
    validatePointIndex(getPolylinePoints(target), patch.pointIndex, diagnostics, ref);
  }
  if (POSITION_REF_KINDS.has(ref.kind) && patch.at && !targetSupportsAt(target)) {
    diagnostics.push(createDiagnostic('missing-position', '目标元素不支持 at 坐标更新。', ref));
  }

  return diagnostics;
}

/**
 * 应用一个 schematic 编辑命令；任何阻断诊断都会以 `SchematicEditError` 抛出。
 */
export function applySchematicEditCommand(ir: SchematicIR, command: SchematicEditCommand): SchematicIR {
  assertCommandCanApply(ir, command);
  return command.type === 'translate'
    ? translateSchematicElementIRUnchecked(
        ir,
        command.ref,
        command.deltaMm,
        command.pointIndex === undefined ? {} : { pointIndex: command.pointIndex }
      )
    : updateSchematicElementIRUnchecked(ir, command.ref, command.patch);
}

/**
 * 平移 schematic IR 中的目标元素。
 */
export function translateSchematicElementIR(
  ir: SchematicIR,
  ref: EditableSchematicElementRef,
  deltaMm: KicadPoint,
  options: SchematicTranslateOptions = {}
): SchematicIR {
  return applySchematicEditCommand(ir, {
    type: 'translate',
    ref,
    deltaMm,
    ...(options.pointIndex === undefined ? {} : { pointIndex: options.pointIndex })
  });
}

/**
 * 更新 schematic IR 中的目标元素字段。
 */
export function updateSchematicElementIR(
  ir: SchematicIR,
  ref: EditableSchematicElementRef,
  patch: EditableSchematicElementPatch
): SchematicIR {
  return applySchematicEditCommand(ir, { type: 'update', ref, patch });
}

/**
 * 收集导出物化前的结构诊断，防止不可表达的 IR 结构静默丢失。
 */
export function collectSchematicMaterializationDiagnostics(
  baseSchematic: KicadSchematic,
  editedIR: SchematicIR
): readonly SchematicEditDiagnostic[] {
  const baseIR = toSchematicIR(baseSchematic);
  const diagnostics: SchematicEditDiagnostic[] = [];

  compareIdentifiedCollection(baseIR.symbols, editedIR.symbols, 'symbol-instance', diagnostics);
  compareIdentifiedCollection(baseIR.wires, editedIR.wires, 'wire', diagnostics);
  compareIdentifiedCollection(baseIR.buses, editedIR.buses, 'bus', diagnostics);
  compareIdentifiedCollection(baseIR.busEntries, editedIR.busEntries, 'bus-entry', diagnostics);
  compareIdentifiedCollection(baseIR.labels, editedIR.labels, 'label', diagnostics);
  compareIdentifiedCollection(baseIR.globalLabels, editedIR.globalLabels, 'global-label', diagnostics);
  compareIdentifiedCollection(baseIR.hierarchicalLabels, editedIR.hierarchicalLabels, 'hierarchical-label', diagnostics);
  compareIdentifiedCollection(baseIR.junctions, editedIR.junctions, 'junction', diagnostics);
  compareIdentifiedCollection(baseIR.noConnects, editedIR.noConnects, 'no-connect', diagnostics);

  baseIR.symbols.forEach((baseSymbol, index) => {
    const editedSymbol = editedIR.symbols[index];
    if (!editedSymbol) {
      return;
    }
    compareIdentifiedCollection(baseSymbol.properties, editedSymbol.properties, 'property', diagnostics);
  });
  comparePolylinePointCounts(baseIR.wires, editedIR.wires, 'wire', diagnostics);
  comparePolylinePointCounts(baseIR.buses, editedIR.buses, 'bus', diagnostics);

  return diagnostics;
}

/**
 * 将编辑后的 Schematic IR 同步回 KiCad schematic AST/CST。
 */
export function materializeKicadSchematicFromIR(
  baseSchematic: KicadSchematic,
  editedIR: SchematicIR
): KicadSchematic {
  const diagnostics = collectSchematicMaterializationDiagnostics(baseSchematic, editedIR);
  const blocking = diagnostics.filter(isBlockingSchematicDiagnostic);
  if (blocking.length > 0) {
    throw new SchematicEditError('原理图编辑结果无法安全导出为 .kicad_sch。', blocking);
  }

  const source = cloneListWithoutSourceText(baseSchematic.source);
  const baseIR = toSchematicIR(baseSchematic);

  materializeSymbolInstanceSources(directChildLists(source, 'symbol'), baseIR.symbols, editedIR.symbols);
  materializePolylineSources(directChildLists(source, 'wire'), baseIR.wires, editedIR.wires);
  materializePolylineSources(directChildLists(source, 'bus'), baseIR.buses, editedIR.buses);
  materializePointNodeSources(directChildLists(source, 'bus_entry'), baseIR.busEntries, editedIR.busEntries);
  materializeLabelSources(directChildLists(source, 'label'), baseIR.labels, editedIR.labels);
  materializeLabelSources(directChildLists(source, 'global_label'), baseIR.globalLabels, editedIR.globalLabels);
  materializeLabelSources(directChildLists(source, 'hierarchical_label'), baseIR.hierarchicalLabels, editedIR.hierarchicalLabels);
  materializePointNodeSources(directChildLists(source, 'junction'), baseIR.junctions, editedIR.junctions);
  materializePointNodeSources(directChildLists(source, 'no_connect'), baseIR.noConnects, editedIR.noConnects);

  return parseKicadSchematicCst(source);
}

function assertCommandCanApply(ir: SchematicIR, command: SchematicEditCommand): void {
  const diagnostics = collectSchematicEditDiagnostics(ir, command);
  const blocking = diagnostics.filter(isBlockingSchematicDiagnostic);
  if (blocking.length > 0) {
    throw new SchematicEditError('原理图编辑命令被阻断。', blocking);
  }
}

function translateSchematicElementIRUnchecked(
  ir: SchematicIR,
  ref: EditableSchematicElementRef,
  deltaMm: KicadPoint,
  options: SchematicTranslateOptions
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
    wires: ir.wires.map((wire) => ref.kind === 'wire' && wire.id === ref.id
      ? { ...wire, points: translatePoints(wire.points, delta, options.pointIndex) }
      : wire),
    buses: ir.buses.map((bus) => ref.kind === 'bus' && bus.id === ref.id
      ? { ...bus, points: translatePoints(bus.points, delta, options.pointIndex) }
      : bus),
    busEntries: ir.busEntries.map((entry) => ref.kind === 'bus-entry' && entry.id === ref.id
      ? withOptional({ ...entry, at: translateOptionalAt(entry.at, delta) })
      : entry),
    junctions: ir.junctions.map((junction) => ref.kind === 'junction' && junction.id === ref.id
      ? withOptional({ ...junction, at: translateOptionalAt(junction.at, delta) })
      : junction),
    noConnects: ir.noConnects.map((noConnect) => ref.kind === 'no-connect' && noConnect.id === ref.id
      ? withOptional({ ...noConnect, at: translateOptionalAt(noConnect.at, delta) })
      : noConnect),
    labels: ir.labels.map((label) => ref.kind === 'label' && label.id === ref.id
      ? withOptional({ ...label, at: translateOptionalAt(label.at, delta) })
      : label),
    globalLabels: ir.globalLabels.map((label) => ref.kind === 'global-label' && label.id === ref.id
      ? withOptional({ ...label, at: translateOptionalAt(label.at, delta) })
      : label),
    hierarchicalLabels: ir.hierarchicalLabels.map((label) => ref.kind === 'hierarchical-label' && label.id === ref.id
      ? withOptional({ ...label, at: translateOptionalAt(label.at, delta) })
      : label)
  };
}

function updateSchematicElementIRUnchecked(
  ir: SchematicIR,
  ref: EditableSchematicElementRef,
  patch: EditableSchematicElementPatch
): SchematicIR {
  return {
    ...ir,
    symbols: ir.symbols.map((symbol) => updateSymbolInstanceIR(symbol, ref, patch)),
    wires: ir.wires.map((wire) => ref.kind === 'wire' && wire.id === ref.id
      ? { ...wire, points: updatePolylinePoints(wire.points, patch) }
      : wire),
    buses: ir.buses.map((bus) => ref.kind === 'bus' && bus.id === ref.id
      ? { ...bus, points: updatePolylinePoints(bus.points, patch) }
      : bus),
    busEntries: ir.busEntries.map((entry) => updatePointNodeIR(entry, ref, patch, 'bus-entry')),
    junctions: ir.junctions.map((junction) => updatePointNodeIR(junction, ref, patch, 'junction')),
    noConnects: ir.noConnects.map((noConnect) => updatePointNodeIR(noConnect, ref, patch, 'no-connect')),
    labels: ir.labels.map((label) => updateLabelIR(label, ref, patch, 'label')),
    globalLabels: ir.globalLabels.map((label) => updateLabelIR(label, ref, patch, 'global-label')),
    hierarchicalLabels: ir.hierarchicalLabels.map((label) => updateLabelIR(label, ref, patch, 'hierarchical-label'))
  };
}

function updateSymbolInstanceIR(
  symbol: SchematicSymbolInstanceIR,
  ref: EditableSchematicElementRef,
  patch: EditableSchematicElementPatch
): SchematicSymbolInstanceIR {
  if (ref.kind === 'symbol-instance' && symbol.id === ref.id) {
    return withOptional({
      ...symbol,
      at: patch.at ? roundAt(patch.at) : symbol.at
    });
  }

  return {
    ...symbol,
    properties: symbol.properties.map((property) => updatePropertyIR(property, ref, patch))
  };
}

function updatePropertyIR(
  property: PropertyIR,
  ref: EditableSchematicElementRef,
  patch: EditableSchematicElementPatch
): PropertyIR {
  if (ref.kind !== 'property' || property.id !== ref.id) {
    return property;
  }

  return withOptional({
    ...property,
    value: patch.value !== undefined ? patch.value : property.value,
    at: patch.at ? roundAt(patch.at) : property.at
  });
}

function updateLabelIR<T extends SchematicLabelLikeIR>(
  label: T,
  ref: EditableSchematicElementRef,
  patch: EditableSchematicElementPatch,
  kind: EditableSchematicElementKind
): T {
  if (ref.kind !== kind || label.id !== ref.id) {
    return label;
  }

  return withOptional({
    ...label,
    text: patch.value !== undefined ? patch.value : label.text,
    at: patch.at ? roundAt(patch.at) : label.at
  }) as T;
}

function updatePointNodeIR<T extends SchematicPointNodeIR>(
  node: T,
  ref: EditableSchematicElementRef,
  patch: EditableSchematicElementPatch,
  kind: EditableSchematicElementKind
): T {
  if (ref.kind !== kind || node.id !== ref.id) {
    return node;
  }

  return withOptional({
    ...node,
    at: patch.at ? roundAt(patch.at) : node.at
  }) as T;
}

function materializeSymbolInstanceSources(
  sources: readonly SExprList[],
  baseItems: readonly SchematicSymbolInstanceIR[],
  editedItems: readonly SchematicSymbolInstanceIR[]
): void {
  baseItems.forEach((baseSymbol, index) => {
    const symbolSource = sources[index];
    const editedSymbol = editedItems.find((symbol) => symbol.id === baseSymbol.id);
    if (!symbolSource || !editedSymbol) {
      return;
    }

    materializeSymbolInstanceSource(symbolSource, baseSymbol, editedSymbol);
  });
}

function materializeSymbolInstanceSource(
  symbolSource: SExprList,
  baseSymbol: SchematicSymbolInstanceIR,
  editedSymbol: SchematicSymbolInstanceIR
): void {
  updatePointChild(symbolSource, 'at', editedSymbol.at);

  const propertySources = directChildLists(symbolSource, 'property');
  baseSymbol.properties.forEach((baseProperty, index) => {
    const propertySource = propertySources[index];
    const editedProperty = editedSymbol.properties.find((property) => property.id === baseProperty.id);
    if (propertySource && editedProperty) {
      writeStringAtom(propertySource, 2, editedProperty.value);
      updatePointChild(propertySource, 'at', editedProperty.at);
    }
  });
}

function materializePolylineSources<T extends SchematicPolylineIR>(
  sources: readonly SExprList[],
  baseItems: readonly T[],
  editedItems: readonly T[]
): void {
  baseItems.forEach((baseItem, index) => {
    const source = sources[index];
    const editedItem = editedItems.find((item) => item.id === baseItem.id);
    if (source && editedItem) {
      updatePtsChild(source, editedItem.points);
    }
  });
}

function materializeLabelSources<T extends SchematicLabelLikeIR>(
  sources: readonly SExprList[],
  baseItems: readonly T[],
  editedItems: readonly T[]
): void {
  baseItems.forEach((baseItem, index) => {
    const labelSource = sources[index];
    const editedItem = editedItems.find((item) => item.id === baseItem.id);
    if (labelSource && editedItem) {
      writeStringAtom(labelSource, 1, editedItem.text);
      updatePointChild(labelSource, 'at', editedItem.at);
    }
  });
}

function materializePointNodeSources<T extends SchematicPointNodeIR>(
  sources: readonly SExprList[],
  baseItems: readonly T[],
  editedItems: readonly T[]
): void {
  baseItems.forEach((baseItem, index) => {
    const source = sources[index];
    const editedItem = editedItems.find((item) => item.id === baseItem.id);
    if (source && editedItem) {
      updatePointChild(source, 'at', editedItem.at);
    }
  });
}

function compareIdentifiedCollection(
  baseItems: readonly { readonly id: string }[],
  editedItems: readonly { readonly id: string }[],
  kind: EditableSchematicElementKind,
  diagnostics: SchematicEditDiagnostic[]
): void {
  if (baseItems.length !== editedItems.length) {
    diagnostics.push(createDiagnostic(
      'materialization-structure-mismatch',
      `${kind} 数量发生变化，当前阶段不支持新增或删除原理图节点。`
    ));
    return;
  }

  baseItems.forEach((baseItem, index) => {
    const editedItem = editedItems[index];
    if (!editedItem || editedItem.id !== baseItem.id) {
      diagnostics.push(createDiagnostic(
        'materialization-target-not-found',
        `${kind} 节点顺序或稳定 id 不匹配：${baseItem.id}`,
        { kind, id: baseItem.id }
      ));
    }
  });
}

function comparePolylinePointCounts<T extends SchematicPolylineIR>(
  baseItems: readonly T[],
  editedItems: readonly T[],
  kind: Extract<EditableSchematicElementKind, 'wire' | 'bus'>,
  diagnostics: SchematicEditDiagnostic[]
): void {
  baseItems.forEach((baseItem, index) => {
    const editedItem = editedItems[index];
    if (editedItem && editedItem.points.length !== baseItem.points.length) {
      diagnostics.push(createDiagnostic(
        'materialization-structure-mismatch',
        `${kind} 点数量发生变化，当前阶段只支持移动既有端点。`,
        { kind, id: baseItem.id }
      ));
    }
  });
}

function findEditableTarget(ir: SchematicIR, ref: EditableSchematicElementRef): unknown {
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

function patchHasSupportedField(kind: EditableSchematicElementKind, patch: EditableSchematicElementPatch): boolean {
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

function updatePolylinePoints(points: readonly KicadPoint[], patch: EditableSchematicElementPatch): readonly KicadPoint[] {
  if (patch.points) {
    return patch.points.map(roundPoint);
  }
  if (patch.pointIndex !== undefined && patch.point) {
    return points.map((point, index) => index === patch.pointIndex ? roundPoint(patch.point!) : point);
  }
  return points;
}

function translatePoints(
  points: readonly KicadPoint[],
  delta: KicadPoint,
  pointIndex: number | undefined
): readonly KicadPoint[] {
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

function formatCoordinate(value: number): string {
  const rounded = roundCoordinate(value);
  if (Number.isInteger(rounded)) {
    return String(rounded);
  }
  return rounded.toFixed(4).replace(/0+$/, '').replace(/\.$/, '');
}

function isFinitePoint(point: KicadPoint): boolean {
  return Number.isFinite(point.x) && Number.isFinite(point.y);
}

function isFiniteAt(at: KicadAt): boolean {
  return isFinitePoint(at) && Number.isFinite(at.rotation);
}

function isPolylineRef(ref: EditableSchematicElementRef): boolean {
  return ref.kind === 'wire' || ref.kind === 'bus';
}

function getPolylinePoints(target: unknown): readonly KicadPoint[] {
  return target && typeof target === 'object' && 'points' in target && Array.isArray(target.points)
    ? target.points
    : [];
}

function targetSupportsAt(target: unknown): target is { readonly at?: KicadAt } {
  return Boolean(target && typeof target === 'object' && 'at' in target);
}

function targetHasAt(target: unknown): target is { readonly at: KicadAt } {
  return targetSupportsAt(target) && target.at !== undefined;
}

function validatePointIndex(
  points: readonly KicadPoint[],
  pointIndex: number,
  diagnostics: SchematicEditDiagnostic[],
  ref: EditableSchematicElementRef
): void {
  if (!Number.isInteger(pointIndex) || pointIndex < 0 || pointIndex >= points.length) {
    diagnostics.push(createDiagnostic('point-index-out-of-range', `点索引 ${pointIndex} 超出当前点列范围。`, ref));
  }
}

function isSupportedRefKind(kind: string): kind is EditableSchematicElementKind {
  return SUPPORTED_REF_KINDS.has(kind as EditableSchematicElementKind);
}

function createDiagnostic(
  code: SchematicEditDiagnosticCode,
  message: string,
  ref?: EditableSchematicElementRef
): SchematicEditDiagnostic {
  return withOptional({
    severity: 'error' as const,
    code,
    message,
    ref
  });
}

function updatePtsChild(source: SExprList, points: readonly KicadPoint[]): void {
  const pts = firstChildList(source, 'pts');
  if (!pts) {
    return;
  }

  const xyLists = directChildLists(pts, 'xy');
  points.forEach((point, index) => {
    const xy = xyLists[index];
    if (xy) {
      updatePointList(xy, point);
    }
  });
}

function updatePointChild(source: SExprList, head: string, point: KicadPoint | undefined): void {
  const pointList = firstChildList(source, head);
  if (!pointList || !point) {
    return;
  }
  updatePointList(pointList, point);
}

function updatePointList(list: SExprList, point: KicadPoint): void {
  writeNumberAtom(list, 1, point.x);
  writeNumberAtom(list, 2, point.y);
}

function writeNumberAtom(list: SExprList, index: number, value: number): void {
  list.items[index] = createNumberAtom(list, value, list.items[index]);
}

function writeStringAtom(list: SExprList, index: number, value: string): void {
  list.items[index] = createStringAtom(list, value, list.items[index]);
}

function createNumberAtom(list: SExprList, value: number, previous?: SExprNode): SExprAtom {
  const raw = formatCoordinate(value);
  return {
    kind: 'atom',
    atomType: 'number',
    value: raw,
    raw,
    span: previous?.span ?? list.span
  };
}

function createStringAtom(list: SExprList, value: string, previous?: SExprNode): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'string',
    value,
    raw: value,
    span: previous?.span ?? list.span
  };
}

function cloneListWithoutSourceText(list: SExprList): SExprList {
  return {
    kind: 'list',
    items: list.items.map(cloneNode),
    span: list.span
  };
}

function cloneNode(node: SExprNode): SExprNode {
  if (node.kind === 'atom') {
    return { ...node };
  }
  return cloneListWithoutSourceText(node);
}
