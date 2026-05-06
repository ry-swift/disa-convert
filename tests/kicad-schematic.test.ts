import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { parseKicadSchematic, SExprParseError, toSchematicIR } from '../src/index.js';

const __dirname = dirname(fileURLToPath(import.meta.url));
const schematicSource = readFileSync(resolve(__dirname, '../MY-STM32/MY-STM32.kicad_sch'), 'utf8');

describe('KiCad schematic root AST and IR mapping', () => {
  it('parses MY-STM32.kicad_sch root metadata', () => {
    const schematic = parseKicadSchematic(schematicSource);

    expect(schematic.version).toBe(20260306);
    expect(schematic.generator).toBe('eeschema');
    expect(schematic.generatorVersion).toBe('10.0');
    expect(schematic.uuid).toBe('bc67bfdc-fd6c-4803-af1d-4fd016dd35ed');
    expect(schematic.paper).toBe('A4');
    expect(schematic.embeddedFonts).toBe(false);
  });

  it('preserves root metadata in initial SchematicIR', () => {
    const schematic = parseKicadSchematic(schematicSource);
    const ir = toSchematicIR(schematic);

    expect(ir).toMatchObject({
      version: 20260306,
      generator: 'eeschema',
      generatorVersion: '10.0',
      uuid: 'bc67bfdc-fd6c-4803-af1d-4fd016dd35ed',
      paper: 'A4',
      embeddedFonts: false
    });
  });

  it('rejects non-schematic roots with typed parse errors', () => {
    expect(() => parseKicadSchematic('(kicad_symbol_lib)')).toThrow(SExprParseError);
  });
});
