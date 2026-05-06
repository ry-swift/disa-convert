import { withOptional } from './cst-utils.js';
import { toSymbolLibraryIR } from './ir.js';
import type {
  KicadSchematic,
  SchematicBusAst,
  SchematicBusEntryAst,
  SchematicBusEntryIR,
  SchematicBusIR,
  SchematicGlobalLabelAst,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelAst,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicInstancesAst,
  SchematicInstancesIR,
  SchematicJunctionAst,
  SchematicJunctionIR,
  SchematicLabelAst,
  SchematicLabelIR,
  SchematicNoConnectAst,
  SchematicNoConnectIR,
  SchematicPathInstanceAst,
  SchematicPathInstanceIR,
  SchematicProjectInstanceAst,
  SchematicProjectInstanceIR,
  SchematicSheetAst,
  SchematicSheetIR,
  SchematicSheetInstancesAst,
  SchematicSheetInstancesIR,
  SchematicSheetPathInstanceAst,
  SchematicSheetPathInstanceIR,
  SchematicSheetPinAst,
  SchematicSheetPinIR,
  SchematicSheetProjectInstanceAst,
  SchematicSheetProjectInstanceIR,
  SchematicSymbolInstanceAst,
  SchematicSymbolInstanceIR,
  SchematicWireAst,
  SchematicWireIR
} from './schematic-types.js';
import type { KicadPropertyAst, PropertyIR } from './types.js';

export function toSchematicIR(schematic: KicadSchematic): SchematicIR {
  return withOptional({
    version: schematic.version,
    generator: schematic.generator,
    generatorVersion: schematic.generatorVersion,
    uuid: schematic.uuid,
    paper: schematic.paper,
    embeddedFonts: schematic.embeddedFonts,
    libSymbols: toSymbolLibraryIR({
      symbols: schematic.libSymbols.symbols,
      unknownEntries: schematic.libSymbols.unknownEntries,
      source: schematic.libSymbols.source ?? schematic.source
    }).symbols,
    symbols: schematic.symbols.map(schematicSymbolToIR),
    wires: schematic.wires.map(schematicWireToIR),
    buses: schematic.buses.map(schematicBusToIR),
    busEntries: schematic.busEntries.map(schematicBusEntryToIR),
    junctions: schematic.junctions.map(schematicJunctionToIR),
    noConnects: schematic.noConnects.map(schematicNoConnectToIR),
    labels: schematic.labels.map(schematicLabelToIR),
    globalLabels: schematic.globalLabels.map(schematicGlobalLabelToIR),
    hierarchicalLabels: schematic.hierarchicalLabels.map(schematicHierarchicalLabelToIR),
    sheets: schematic.sheets.map(schematicSheetToIR),
    sheetInstances: schematicSheetInstancesToIR(schematic.sheetInstances, 'sheet-instance')
  });
}

function schematicSymbolToIR(symbol: SchematicSymbolInstanceAst, index: number): SchematicSymbolInstanceIR {
  const id = symbol.uuid ? `schematic-symbol:${symbol.uuid}` : `schematic-symbol:${index}`;

  return withOptional({
    id,
    libId: symbol.libId,
    at: symbol.at,
    unit: symbol.unit,
    bodyStyle: symbol.bodyStyle,
    uuid: symbol.uuid,
    properties: symbol.properties.map((property) => schematicPropertyToIR(property, id)),
    pins: symbol.pins.map((pin) => withOptional({
      number: pin.number,
      uuid: pin.uuid
    })),
    instances: symbol.instances ? schematicInstancesToIR(symbol.instances) : undefined
  });
}

function schematicPropertyToIR(property: KicadPropertyAst, symbolId: string): PropertyIR {
  return withOptional({
    id: `${symbolId}/property:${property.key}`,
    key: property.key,
    value: property.value,
    at: property.at,
    hidden: property.hidden,
    effects: property.effects
  });
}

function schematicInstancesToIR(instances: SchematicInstancesAst): SchematicInstancesIR {
  return {
    projects: instances.projects.map(schematicProjectInstanceToIR)
  };
}

function schematicProjectInstanceToIR(project: SchematicProjectInstanceAst): SchematicProjectInstanceIR {
  return {
    name: project.name,
    paths: project.paths.map(schematicPathInstanceToIR)
  };
}

function schematicPathInstanceToIR(path: SchematicPathInstanceAst): SchematicPathInstanceIR {
  return withOptional({
    path: path.path,
    reference: path.reference,
    unit: path.unit
  });
}

function schematicWireToIR(wire: SchematicWireAst, index: number): SchematicWireIR {
  return withOptional({
    id: stableNodeId('wire', wire.uuid, index),
    points: wire.points,
    stroke: wire.stroke,
    uuid: wire.uuid
  });
}

function schematicBusToIR(bus: SchematicBusAst, index: number): SchematicBusIR {
  return withOptional({
    id: stableNodeId('bus', bus.uuid, index),
    points: bus.points,
    stroke: bus.stroke,
    uuid: bus.uuid
  });
}

function schematicBusEntryToIR(entry: SchematicBusEntryAst, index: number): SchematicBusEntryIR {
  return withOptional({
    id: stableNodeId('bus-entry', entry.uuid, index),
    at: entry.at,
    size: entry.size,
    stroke: entry.stroke,
    uuid: entry.uuid
  });
}

function schematicJunctionToIR(junction: SchematicJunctionAst, index: number): SchematicJunctionIR {
  return withOptional({
    id: stableNodeId('junction', junction.uuid, index),
    at: junction.at,
    diameter: junction.diameter,
    color: junction.color,
    uuid: junction.uuid
  });
}

function schematicNoConnectToIR(noConnect: SchematicNoConnectAst, index: number): SchematicNoConnectIR {
  return withOptional({
    id: stableNodeId('no-connect', noConnect.uuid, index),
    at: noConnect.at,
    uuid: noConnect.uuid
  });
}

function schematicLabelToIR(label: SchematicLabelAst, index: number): SchematicLabelIR {
  const id = stableNodeId('label', label.uuid, index);
  return withOptional({
    id,
    text: label.text,
    at: label.at,
    fieldsAutoplaced: label.fieldsAutoplaced,
    effects: label.effects,
    properties: label.properties.map((property) => schematicPropertyToIR(property, id)),
    uuid: label.uuid
  });
}

function schematicGlobalLabelToIR(label: SchematicGlobalLabelAst, index: number): SchematicGlobalLabelIR {
  const id = stableNodeId('global-label', label.uuid, index);
  return withOptional({
    id,
    text: label.text,
    at: label.at,
    fieldsAutoplaced: label.fieldsAutoplaced,
    effects: label.effects,
    properties: label.properties.map((property) => schematicPropertyToIR(property, id)),
    shape: label.shape,
    uuid: label.uuid
  });
}

function schematicHierarchicalLabelToIR(
  label: SchematicHierarchicalLabelAst,
  index: number
): SchematicHierarchicalLabelIR {
  const id = stableNodeId('hierarchical-label', label.uuid, index);
  return withOptional({
    id,
    text: label.text,
    at: label.at,
    fieldsAutoplaced: label.fieldsAutoplaced,
    effects: label.effects,
    properties: label.properties.map((property) => schematicPropertyToIR(property, id)),
    shape: label.shape,
    uuid: label.uuid
  });
}

function schematicSheetToIR(sheet: SchematicSheetAst, index: number): SchematicSheetIR {
  const id = stableNodeId('sheet', sheet.uuid, index);
  return withOptional({
    id,
    at: sheet.at,
    size: sheet.size,
    fieldsAutoplaced: sheet.fieldsAutoplaced,
    stroke: sheet.stroke,
    fill: sheet.fill,
    properties: sheet.properties.map((property) => schematicPropertyToIR(property, id)),
    pins: sheet.pins.map((pin, pinIndex) => schematicSheetPinToIR(pin, id, pinIndex)),
    instances: sheet.instances ? schematicSheetInstancesToIR(sheet.instances, `${id}/instance`) : undefined,
    uuid: sheet.uuid
  });
}

function schematicSheetPinToIR(pin: SchematicSheetPinAst, sheetId: string, index: number): SchematicSheetPinIR {
  return withOptional({
    id: stableNodeId(`${sheetId}/pin`, pin.uuid, index),
    name: pin.name,
    electricalType: pin.electricalType,
    at: pin.at,
    effects: pin.effects,
    uuid: pin.uuid
  });
}

function schematicSheetInstancesToIR(
  instances: SchematicSheetInstancesAst,
  idPrefix: string
): SchematicSheetInstancesIR {
  return {
    paths: instances.paths.map((path, index) => schematicSheetPathInstanceToIR(path, idPrefix, index)),
    projects: instances.projects.map((project) => schematicSheetProjectInstanceToIR(project, idPrefix))
  };
}

function schematicSheetProjectInstanceToIR(
  project: SchematicSheetProjectInstanceAst,
  idPrefix: string
): SchematicSheetProjectInstanceIR {
  return {
    name: project.name,
    paths: project.paths.map((path, index) => schematicSheetPathInstanceToIR(path, `${idPrefix}/project:${project.name}`, index))
  };
}

function schematicSheetPathInstanceToIR(
  path: SchematicSheetPathInstanceAst,
  idPrefix: string,
  index: number
): SchematicSheetPathInstanceIR {
  return withOptional({
    id: `${idPrefix}/path:${path.path || index}`,
    path: path.path,
    page: path.page
  });
}

function stableNodeId(prefix: string, uuid: string | undefined, index: number): string {
  return uuid ? `${prefix}:${uuid}` : `${prefix}:${index}`;
}
