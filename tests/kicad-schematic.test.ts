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

  it('parses embedded library symbols and schematic symbol instances separately', () => {
    const schematic = parseKicadSchematic(schematicSource);

    expect(schematic.libSymbols.symbols).toHaveLength(5);
    expect(schematic.libSymbols.symbols.map((symbol) => symbol.name)).toContain('Driver_FET:TLP250');
    expect(schematic.symbols).toHaveLength(7);
    expect(schematic.symbols.filter((symbol) => symbol.libId !== 'Device:D_Zener')).toHaveLength(6);

    const firstSymbol = schematic.symbols[0];
    expect(firstSymbol?.libId).toBe('Device:R');
    expect(firstSymbol?.properties.find((property) => property.key === 'Reference')?.value).toBe('R1');
    expect(firstSymbol?.pins).toHaveLength(2);
    expect(firstSymbol?.pins.every((pin) => pin.uuid !== undefined)).toBe(true);
    expect(firstSymbol?.instances?.projects[0]?.paths[0]).toMatchObject({
      reference: 'R1',
      unit: 1
    });
  });

  it('projects embedded library symbols and schematic instances into SchematicIR', () => {
    const ir = toSchematicIR(parseKicadSchematic(schematicSource));

    expect(ir.libSymbols).toHaveLength(5);
    expect(ir.libSymbols.map((symbol) => symbol.name)).toContain('Driver_FET:TLP250');
    expect(ir.symbols).toHaveLength(7);
    expect(ir.symbols.filter((symbol) => symbol.libId !== 'Device:D_Zener')).toHaveLength(6);

    const firstSymbol = ir.symbols[0];
    expect(firstSymbol).toMatchObject({
      id: 'schematic-symbol:042e2a9c-0b1a-4b7e-8d47-55df32abe202',
      libId: 'Device:R',
      uuid: '042e2a9c-0b1a-4b7e-8d47-55df32abe202'
    });
    expect(firstSymbol?.properties.find((property) => property.key === 'Reference')?.value).toBe('R1');
    expect(firstSymbol?.pins).toHaveLength(2);
    expect(firstSymbol?.instances?.projects[0]?.paths[0]?.reference).toBe('R1');
  });
});
