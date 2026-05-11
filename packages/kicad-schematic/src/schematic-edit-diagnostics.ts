import { withOptional, type KicadAt, type KicadPoint } from '@kicad-interop/core';
import { toSchematicIR } from './schematic-ir.js';
import type { KicadSchematic, SchematicIR } from './schematic-types.js';
import {
  POSITION_REF_KINDS,
  SUPPORTED_REF_KINDS,
  type EditableSchematicElementKind,
  type EditableSchematicElementPatch,
  type EditableSchematicElementRef,
  type SchematicEditCommand,
  type SchematicEditDiagnostic,
  type SchematicEditDiagnosticCode,
  type SchematicPolylineIR
} from './schematic-edit-types.js';
import {
  isFiniteAt,
  isFinitePoint
} from './schematic-edit-geometry.js';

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

export function isPolylineRef(ref: EditableSchematicElementRef): boolean {
  return ref.kind === 'wire' || ref.kind === 'bus';
}

export function getPolylinePoints(target: unknown): readonly KicadPoint[] {
  return target && typeof target === 'object' && 'points' in target && Array.isArray(target.points)
    ? target.points
    : [];
}

export function targetSupportsAt(target: unknown): target is { readonly at?: KicadAt } {
  return Boolean(target && typeof target === 'object' && 'at' in target);
}

export function targetHasAt(target: unknown): target is { readonly at: KicadAt } {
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

export function createDiagnostic(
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
