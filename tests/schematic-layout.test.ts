import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { parseKicadSchematic, toSchematicIR, type SchematicIR } from '../src/index.js';
import {
  createSchematicBounds,
  createSchematicLayout,
  schematicPointToSvgPoint,
  transformSchematicLocalPoint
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
    expect(layout.page).toEqual({ name: 'A4', width: 297, height: 210 });
    expect(layout.bounds).toMatchObject({ minX: 0, minY: 0, maxX: 297, maxY: 210 });
    expect(layout.bounds.maxX).toBeGreaterThan(layout.bounds.minX);
    expect(layout.bounds.maxY).toBeGreaterThan(layout.bounds.minY);
    expect(Object.values(layout.bounds).every(Number.isFinite)).toBe(true);
  });

  it('uses stable fallback bounds for empty schematics', () => {
    const bounds = createSchematicBounds({});

    expect(bounds).toEqual({ minX: -10, minY: -10, maxX: 10, maxY: 10 });
  });

  it('keeps KiCad schematic page coordinates in SVG world space', () => {
    expect(schematicPointToSvgPoint({ x: 3, y: 4 })).toEqual({ x: 3, y: 4 });
  });

  it('converts symbol-local Y-up coordinates into schematic page Y-down placement', () => {
    expect(transformSchematicLocalPoint({ x: 0, y: 7.62 }, { x: 100, y: 50, rotation: 0 })).toEqual({
      x: 100,
      y: 42.38
    });
    expect(transformSchematicLocalPoint({ x: 0, y: 3.81 }, { x: 100, y: 50, rotation: 270 }).x).toBeCloseTo(96.19);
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
