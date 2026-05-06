import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { describe, expect, it } from 'vitest';

const source = readFileSync(resolve(process.cwd(), 'src/web/pixi/SchematicCanvas.ts'), 'utf8');

describe('SchematicCanvas interaction contracts', () => {
  it('renders real embedded symbol primitives instead of only schematic placeholders', () => {
    expect(source).toContain('function drawSymbolInstance');
    expect(source).toContain('drawSymbolGraphic');
    expect(source).toContain('drawSymbolPin');
    expect(source).toContain('drawSchematicProperty');
    expect(source).toContain('symbol.pinNumbers?.hidden !== true');
    expect(source).toContain('symbol.pinNames?.hidden !== true');
  });

  it('keeps pan and zoom available from the canvas and selectable overlays', () => {
    expect(source).toContain("addEventListener('wheel'");
    expect(source).toContain('globalpointermove');
    expect(source).toContain('app.stage.hitArea = new Rectangle(0, 0, app.screen.width, app.screen.height)');
    expect(source).not.toContain('stopPropagation');
    expect(source).not.toContain('SELECTED_COLOR');
  });

  it('keeps visible PixiJS schematic geometry proportional during zoom', () => {
    expect(source).toContain('const size = sizeMm * viewport.scale * WORKSHEET_TEXT_FONT_SCALE');
    expect(source).toContain('return base * scale');
    expect(source).toContain('return DEFAULT_WIRE_WIDTH_MM * scale');
    expect(source).not.toContain('Math.max(3.5, Math.min(12');
    expect(source).not.toContain('Math.max(8, Math.min(72');
    expect(source).not.toContain('fontSize * 0.13');
  });
});
