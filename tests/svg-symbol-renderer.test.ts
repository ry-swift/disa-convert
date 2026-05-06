import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { parseKicadSymbolLibrary, toSymbolLibraryIR, type SymbolLibraryIR } from '../src/kicad/index.js';
import { createKicadSymbolSvgExportPayload } from '../src/web/export/kicad-symbol-export.js';
import { renderSymbolLibraryToSvg } from '../src/web/render/svg-symbol-renderer.js';

const projectRoot = resolve(dirname(fileURLToPath(import.meta.url)), '..');

describe('renderSymbolLibraryToSvg', () => {
  it('为 TLP250 生成确定性 SVG，并按图层拆分符号本体、引脚和属性', () => {
    const ir = loadTlp250IR();
    const first = renderSymbolLibraryToSvg(ir);
    const second = renderSymbolLibraryToSvg(ir);

    expect(first).toBe(second);
    expect(first).toContain('data-kicad-renderer="symbol-ir-svg"');
    expect(first).toContain('<g data-layer="symbol-body">');
    expect(first).toContain('<g data-layer="pins">');
    expect(first).toContain('<g data-layer="properties">');
    expect(first).toContain('viewBox="');
    expect(first).toContain('TLP250');
  });

  it('覆盖 KiCad v1 图元、stroke/fill 样式和 SVG 文本转义', () => {
    const svg = renderSymbolLibraryToSvg(parseFixtureToIR(`
      (kicad_symbol_lib
        (version 20251024)
        (generator "vitest")
        (symbol "SvgCoverage"
          (property "Reference" "U"
            (at 0 7.62 0)
            (effects (font (size 1.27 1.27)))
          )
          (symbol "SvgCoverage_0_1"
            (rectangle
              (start -2.54 2.54)
              (end 2.54 -2.54)
              (stroke (width 0.254) (type default))
              (fill (type background))
            )
            (polyline
              (pts (xy -2.54 0) (xy -1.27 1.27) (xy 0 0))
              (stroke (width 0.1524) (type dash))
              (fill (type none))
            )
            (circle
              (center 3.81 0)
              (radius 0.635)
              (stroke (width 0.1524) (type dot))
              (fill (type outline))
            )
            (arc
              (start 5.08 0)
              (mid 6.35 1.27)
              (end 7.62 0)
              (stroke (width 0.1524) (type dash_dot))
              (fill (type none))
            )
            (bezier
              (pts (xy -5.08 -2.54) (xy -4.445 -1.27) (xy -3.175 -1.27) (xy -2.54 -2.54))
              (stroke (width 0.1524) (type dash_dot_dot))
              (fill (type none))
            )
            (text "<unsafe&text>"
              (at 0 -5.08 90)
              (effects
                (font (size 1.27 1.27) (bold yes) (italic yes))
                (justify left top)
              )
            )
          )
        )
      )
    `));

    expect(svg).toContain('data-kicad-kind="rectangle"');
    expect(svg).toContain('data-kicad-kind="polyline"');
    expect(svg).toContain('data-kicad-kind="circle"');
    expect(svg).toContain('data-kicad-kind="arc"');
    expect(svg).toContain('data-kicad-kind="bezier"');
    expect(svg).toContain('stroke-dasharray=');
    expect(svg).toContain('&lt;unsafe&amp;text&gt;');
    expect(svg).not.toContain('<unsafe');
  });

  it('默认隐藏 hidden pin，并允许显式包含隐藏 pin', () => {
    const ir = parseFixtureToIR(`
      (kicad_symbol_lib
        (version 20251024)
        (generator "vitest")
        (symbol "HiddenPin"
          (symbol "HiddenPin_1_1"
            (pin input line
              (at -5.08 0 0)
              (length 2.54)
              (hide yes)
              (name "HIDDEN_NAME" (effects (font (size 1.27 1.27))))
              (number "99" (effects (font (size 1.27 1.27))))
            )
          )
        )
      )
    `);

    expect(renderSymbolLibraryToSvg(ir)).not.toContain('data-pin-number="99"');
    expect(renderSymbolLibraryToSvg(ir, { includeHiddenPins: true })).toContain('data-pin-number="99"');
  });

  it('依据源文件 number effects 字号推导水平 pin 编号与 pin 线的间距', () => {
    const svg = renderSymbolLibraryToSvg(parseFixtureToIR(`
      (kicad_symbol_lib
        (version 20251024)
        (generator "vitest")
        (symbol "PinNumberSpacing"
          (symbol "PinNumberSpacing_1_1"
            (pin input line
              (at -5.08 0 0)
              (length 2.54)
              (name "IN" (effects (font (size 1.27 1.27))))
              (number "8" (effects (font (size 1.27 1.27))))
            )
          )
        )
      )
    `));

    expect(svg).toContain('data-kicad-kind="pin-number"');
    expect(svg).toContain('class="stroked-text"');
    expect(svg).toContain('font-size="1.27"');
    expect(svg).toContain('y="-0.4175"');
    expect(svg).not.toContain('y="-0.9"');
  });

  it('pin 编号间距随源文件字号等比例变化', () => {
    const svg = renderSymbolLibraryToSvg(parseFixtureToIR(`
      (kicad_symbol_lib
        (version 20251024)
        (generator "vitest")
        (symbol "PinNumberSourceSize"
          (symbol "PinNumberSourceSize_1_1"
            (pin input line
              (at -5.08 0 0)
              (length 2.54)
              (name "IN" (effects (font (size 1.27 1.27))))
              (number "8" (effects (font (size 2.54 2.54))))
            )
          )
        )
      )
    `));

    expect(svg).toContain('font-size="2.54"');
    expect(svg).toContain('y="-0.835"');
  });

  it('尊重 symbol 级 pin_names 和 pin_numbers 可见性，并支持调用方覆盖', () => {
    const ir = parseFixtureToIR(`
      (kicad_symbol_lib
        (version 20251024)
        (generator "vitest")
        (symbol "PinVisibility"
          (pin_names (hide yes) (offset 0.762))
          (pin_numbers (hide yes))
          (symbol "PinVisibility_1_1"
            (pin input line
              (at -5.08 0 0)
              (length 2.54)
              (name "VISIBLE_NAME" (effects (font (size 1.27 1.27))))
              (number "42" (effects (font (size 1.27 1.27))))
            )
          )
        )
      )
    `);

    const defaultSvg = renderSymbolLibraryToSvg(ir);
    expect(defaultSvg).not.toContain('VISIBLE_NAME');
    expect(defaultSvg).not.toContain('data-pin-number="42"');

    const overriddenSvg = renderSymbolLibraryToSvg(ir, { showPinNames: true, showPinNumbers: true });
    expect(overriddenSvg).toContain('VISIBLE_NAME');
    expect(overriddenSvg).toContain('data-pin-number="42"');
  });

  it('创建可下载的 SVG payload，并复用安全文件名清理', () => {
    const payload = createKicadSymbolSvgExportPayload(loadTlp250IR(), {
      filename: '../TLP250 Demo.kicad_sym'
    });

    expect(payload.filename).toBe('TLP250_Demo.svg');
    expect(payload.mimeType).toBe('image/svg+xml;charset=utf-8');
    expect(payload.content).toContain('<svg xmlns="http://www.w3.org/2000/svg"');
    expect(payload.content).toContain('data-kicad-renderer="symbol-ir-svg"');
    expect(payload.sizeBytes).toBeGreaterThan(1000);
  });
});

function loadTlp250IR(): SymbolLibraryIR {
  return parseFixtureToIR(readFileSync(resolve(projectRoot, 'tlp250.kicad_sym'), 'utf8'));
}

function parseFixtureToIR(source: string): SymbolLibraryIR {
  return toSymbolLibraryIR(parseKicadSymbolLibrary(source));
}
