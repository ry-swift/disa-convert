import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import {
  parseKicadSchematic,
  parseSExprDocument,
  serializeKicadSchematic,
  SExprParseError,
  toSchematicIR,
  type SExprNode
} from '../src/index.js';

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

  it('parses fixture connectivity and root sheet instance metadata', () => {
    const schematic = parseKicadSchematic(schematicSource);
    const ir = toSchematicIR(schematic);

    expect(schematic.wires).toHaveLength(28);
    expect(schematic.junctions).toHaveLength(6);
    expect(schematic.wires[0]?.points).toHaveLength(2);
    expect(schematic.wires[0]?.uuid).toBeDefined();
    expect(schematic.junctions[0]?.diameter).toBe(0);
    expect(schematic.sheetInstances.paths[0]?.path).toBe('/');
    expect(schematic.sheetInstances.paths[0]?.page).toBe('1');
    expect(ir.wires).toHaveLength(28);
    expect(ir.junctions).toHaveLength(6);
  });

  it('parses synthetic bus, labels and sheet hierarchy coverage gaps', () => {
    const source = `
      (kicad_sch
        (version 20260306)
        (generator "eeschema")
        (paper "A4")
        (bus
          (pts (xy 0 0) (xy 10 0))
          (stroke (width 0) (type default))
          (uuid "00000000-0000-0000-0000-000000000001"))
        (bus_entry
          (at 10 0)
          (size 2.54 2.54)
          (stroke (width 0) (type default))
          (uuid "00000000-0000-0000-0000-000000000002"))
        (no_connect
          (at 20 0)
          (uuid "00000000-0000-0000-0000-000000000003"))
        (label "LOCAL"
          (at 0 5 0)
          (effects (font (size 1.27 1.27)))
          (uuid "00000000-0000-0000-0000-000000000004"))
        (global_label "GLOBAL"
          (shape input)
          (at 0 10 0)
          (effects (font (size 1.27 1.27)))
          (uuid "00000000-0000-0000-0000-000000000005"))
        (hierarchical_label "HIER"
          (shape input)
          (at 0 15 0)
          (effects (font (size 1.27 1.27)))
          (uuid "00000000-0000-0000-0000-000000000006"))
        (sheet
          (at 30 30)
          (size 20 10)
          (fields_autoplaced yes)
          (stroke (width 0.1524) (type default))
          (fill (color 0 0 0 0.0000))
          (uuid "00000000-0000-0000-0000-000000000007")
          (property "Sheetname" "Child"
            (at 30 29 0)
            (effects (font (size 1.27 1.27))))
          (pin "IN" input
            (at 30 35 180)
            (effects (font (size 1.27 1.27)))
            (uuid "00000000-0000-0000-0000-000000000008"))
          (instances
            (project "synthetic"
              (path "/child"
                (page "2")))))
        (sheet_instances
          (path "/"
            (page "1")))
        (embedded_fonts no))
    `;

    const schematic = parseKicadSchematic(source);

    expect(schematic.buses).toHaveLength(1);
    expect(schematic.busEntries).toHaveLength(1);
    expect(schematic.noConnects).toHaveLength(1);
    expect(schematic.labels).toHaveLength(1);
    expect(schematic.globalLabels).toHaveLength(1);
    expect(schematic.hierarchicalLabels).toHaveLength(1);
    expect(schematic.sheets).toHaveLength(1);
    expect(schematic.sheets[0]?.pins).toHaveLength(1);
    expect(schematic.sheets[0]?.pins[0]?.electricalType).toBe('input');
    expect(schematic.sheetInstances.paths[0]?.path).toBe('/');
  });

  it('serializes unedited schematics back to the original source by default', () => {
    const schematic = parseKicadSchematic(schematicSource);

    expect(serializeKicadSchematic(schematic)).toBe(schematicSource);
  });

  it('formats schematic CST without changing S-expression tokens', () => {
    const schematic = parseKicadSchematic(schematicSource);
    const formatted = serializeKicadSchematic(schematic, { format: 'kicad' });
    const reparsed = parseKicadSchematic(formatted);

    expect(flattenSExpr(formatted)).toEqual(flattenSExpr(schematicSource));
    expect(reparsed.version).toBe(schematic.version);
    expect(reparsed.libSymbols.symbols).toHaveLength(schematic.libSymbols.symbols.length);
    expect(reparsed.symbols).toHaveLength(schematic.symbols.length);
    expect(reparsed.wires).toHaveLength(schematic.wires.length);
    expect(reparsed.junctions).toHaveLength(schematic.junctions.length);
    expect(reparsed.sheetInstances.paths[0]?.path).toBe('/');
  });

  it('preserves unknown schematic root nodes during serialization', () => {
    const sourceWithFutureToken = schematicSource.replace(
      /\n\t\(embedded_fonts no\)\n\)\n$/,
      '\n\t(future_schematic_token (nested yes))\n\t(embedded_fonts no)\n)\n'
    );
    const schematic = parseKicadSchematic(sourceWithFutureToken);

    expect(schematic.unknownEntries.map((entry) => entry.head)).toContain('future_schematic_token');
    expect(serializeKicadSchematic(schematic)).toContain('future_schematic_token');
  });
});

function flattenSExpr(source: string): readonly string[] {
  const document = parseSExprDocument(source);
  const tokens: string[] = [];
  for (const expression of document.expressions) {
    appendNodeTokens(expression, tokens);
  }
  return tokens;
}

function appendNodeTokens(node: SExprNode, tokens: string[]): void {
  if (node.kind === 'atom') {
    tokens.push(`${node.atomType}:${node.raw}`);
    return;
  }

  tokens.push('(');
  for (const item of node.items) {
    appendNodeTokens(item, tokens);
  }
  tokens.push(')');
}
