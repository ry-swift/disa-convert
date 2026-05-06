import { withOptional } from './cst-utils.js';
import { toSymbolLibraryIR } from './ir.js';
import type {
  KicadSchematic,
  SchematicIR,
  SchematicInstancesAst,
  SchematicInstancesIR,
  SchematicPathInstanceAst,
  SchematicPathInstanceIR,
  SchematicProjectInstanceAst,
  SchematicProjectInstanceIR,
  SchematicSymbolInstanceAst,
  SchematicSymbolInstanceIR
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
    symbols: schematic.symbols.map(schematicSymbolToIR)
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
