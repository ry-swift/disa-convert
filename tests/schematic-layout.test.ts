import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { parseKicadSchematic, toSchematicIR, type SchematicIR } from '../src/index.js';
import {
  createSchematicBounds,
  createSchematicLayout,
  schematicPointToSvgPoint
} from '../src/web/render/schematic-layout.js';

const __dirname = dirname(fileURLToPath(import.meta.url));
const schematicSource = readFileSync(resolve(__dirname, '../MY-STM32/MY-STM32.kicad_sch'), 'utf8');

describe('createSchematicLayout', () => {
  it('collects MY-STM32 schematic render items and finite bounds', () => {
    const ir = toSchematicIR(parseKicadSchematic(schematicSource));
    const layout = createSchematicLayout(ir);

    expect(layout.symbols).toHaveLength(7);
    expect(layout.wires).toHaveLength(28);
    expect(layout.junctions).toHaveLength(6);
    expect(layout.bounds.maxX).toBeGreaterThan(layout.bounds.minX);
    expect(layout.bounds.maxY).toBeGreaterThan(layout.bounds.minY);
    expect(Object.values(layout.bounds).every(Number.isFinite)).toBe(true);
  });

  it('uses stable fallback bounds for empty schematics', () => {
    const bounds = createSchematicBounds({});

    expect(bounds).toEqual({ minX: -10, minY: -10, maxX: 10, maxY: 10 });
  });

  it('keeps X and flips Y for SVG world coordinates', () => {
    expect(schematicPointToSvgPoint({ x: 3, y: 4 })).toEqual({ x: 3, y: -4 });
  });

  it('does not throw when symbol instance libId has no embedded symbol match', () => {
    const ir: SchematicIR = {
      libSymbols: [],
      symbols: [{ id: 'schematic-symbol:test', libId: 'Missing:Symbol', properties: [], pins: [] }],
      wires: [],
      buses: [],
      busEntries: [],
      junctions: [],
      noConnects: [],
      labels: [],
      globalLabels: [],
      hierarchicalLabels: [],
      sheets: [],
      sheetInstances: { paths: [], projects: [] }
    };

    const layout = createSchematicLayout(ir);

    expect(layout.symbols).toHaveLength(1);
    expect(layout.symbols[0]?.symbol).toBeUndefined();
  });
});
