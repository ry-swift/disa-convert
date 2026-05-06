import { withOptional } from './cst-utils.js';
import type { KicadSchematic, SchematicIR } from './schematic-types.js';

export function toSchematicIR(schematic: KicadSchematic): SchematicIR {
  return withOptional({
    version: schematic.version,
    generator: schematic.generator,
    generatorVersion: schematic.generatorVersion,
    uuid: schematic.uuid,
    paper: schematic.paper,
    embeddedFonts: schematic.embeddedFonts
  });
}
