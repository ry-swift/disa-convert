import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { parseKicadSchematic, toSchematicIR } from '../src/index.js';
import { renderSchematicToSvg } from '../src/web/render/svg-schematic-renderer.js';

const __dirname = dirname(fileURLToPath(import.meta.url));
const schematicSource = readFileSync(resolve(__dirname, '../MY-STM32/MY-STM32.kicad_sch'), 'utf8');

function renderFixture(): string {
  return renderSchematicToSvg(toSchematicIR(parseKicadSchematic(schematicSource)));
}

describe('renderSchematicToSvg', () => {
  it('renders MY-STM32 schematic symbol instances deterministically', () => {
    const first = renderFixture();
    const second = renderFixture();

    expect(first).toBe(second);
    expect(first).toContain('<svg xmlns="http://www.w3.org/2000/svg"');
    expect(first).toContain('data-kicad-renderer="schematic-ir-svg"');
    expect(first).toContain('data-layer="symbols"');
    expect(first).toContain('data-kicad-kind="symbol-instance"');
    expect(first).toContain('data-lib-id="Device:R"');
    expect(first).toContain('schematic-symbol:042e2a9c-0b1a-4b7e-8d47-55df32abe202');
  });

  it('renders fixture connectivity layers', () => {
    const svg = renderFixture();

    expect(svg).toContain('data-layer="wires"');
    expect(svg).toContain('data-layer="junctions"');
    expect(svg).toContain('data-kicad-kind="wire"');
    expect(svg).toContain('data-kicad-kind="junction"');
  });

  it('escapes schematic labels and sheet property values', () => {
    const source = `
      (kicad_sch
        (version 20260306)
        (generator "eeschema")
        (paper "A4")
        (label "<unsafe&text>"
          (at 0 5 0)
          (effects (font (size 1.27 1.27)))
          (uuid "00000000-0000-0000-0000-000000000004"))
        (no_connect
          (at 20 0)
          (uuid "00000000-0000-0000-0000-000000000003"))
        (sheet
          (at 30 30)
          (size 20 10)
          (stroke (width 0.1524) (type default))
          (fill (color 255 255 194 1))
          (uuid "00000000-0000-0000-0000-000000000007")
          (property "Sheetname" "<sheet&name>"
            (at 30 29 0)
            (effects (font (size 1.27 1.27))))
          (pin "IN" input
            (at 30 35 180)
            (effects (font (size 1.27 1.27)))
            (uuid "00000000-0000-0000-0000-000000000008")))
        (sheet_instances (path "/" (page "1")))
        (embedded_fonts no))
    `;

    const svg = renderSchematicToSvg(toSchematicIR(parseKicadSchematic(source)));

    expect(svg).toContain('&lt;unsafe&amp;text&gt;');
    expect(svg).toContain('&lt;sheet&amp;name&gt;');
    expect(svg).not.toContain('<unsafe');
    expect(svg).not.toContain('<sheet&name>');
    expect(svg).toContain('data-kicad-kind="no-connect"');
    expect(svg).toContain('data-kicad-kind="sheet"');
  });
});
