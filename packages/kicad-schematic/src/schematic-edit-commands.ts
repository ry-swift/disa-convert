import type { KicadPoint } from '@kicad-interop/core';
import { withOptional } from '@kicad-interop/core';
import type { PropertyIR } from '@kicad-interop/symbol';
import type {
  SchematicBusEntryIR,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicJunctionIR,
  SchematicLabelIR,
  SchematicNoConnectIR,
  SchematicSymbolInstanceIR
} from './schematic-types.js';
import {
  SchematicEditError,
  type EditableSchematicElementKind,
  type EditableSchematicElementPatch,
  type EditableSchematicElementRef,
  type SchematicEditCommand,
  type SchematicLabelLikeIR,
  type SchematicPointNodeIR,
  type SchematicTranslateOptions
} from './schematic-edit-types.js';
import {
  collectSchematicEditDiagnostics,
  isBlockingSchematicDiagnostic
} from './schematic-edit-diagnostics.js';
import {
  roundAt,
  roundPoint,
  translateOptionalAt,
  translatePoints,
  updatePolylinePoints
} from './schematic-edit-geometry.js';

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
