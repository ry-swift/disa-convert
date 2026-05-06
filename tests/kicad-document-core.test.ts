import { describe, expect, it } from 'vitest';
import type {
  FillStyle,
  KicadAt,
  KicadPoint,
  SExprList,
  StrokeStyle,
  TextEffects,
  UnknownKiCadEntry
} from '../src/index.js';

describe('KiCad document core shared types', () => {
  it('keeps shared coordinate and style types importable from the public entrypoint', () => {
    const point: KicadPoint = { x: 1.27, y: -2.54 };
    const at: KicadAt = { x: 0, y: 1.27, rotation: 90 };
    const stroke: StrokeStyle = { width: 0.15, type: 'default', color: [0, 0, 0, 0], unknownEntries: [] };
    const fill: FillStyle = { type: 'background', unknownEntries: [] };

    expect(point).toEqual({ x: 1.27, y: -2.54 });
    expect(at.rotation).toBe(90);
    expect(stroke.color).toEqual([0, 0, 0, 0]);
    expect(fill.type).toBe('background');
  });

  it('represents text effects and unknown CST-backed entries without symbol-specific types', () => {
    const source: SExprList = {
      kind: 'list',
      items: [],
      span: {
        start: { offset: 0, line: 1, column: 1 },
        end: { offset: 18, line: 1, column: 19 }
      }
    };
    const unknownEntry: UnknownKiCadEntry = { head: 'future_token', source };
    const effects: TextEffects = {
      font: {
        size: { x: 1.27, y: 1.27 },
        bold: true
      },
      justify: ['left', 'top'],
      unknownEntries: [unknownEntry]
    };

    expect(effects.font?.size).toEqual({ x: 1.27, y: 1.27 });
    expect(effects.justify).toEqual(['left', 'top']);
    expect(effects.unknownEntries[0]?.head).toBe('future_token');
    expect(effects.unknownEntries[0]?.source).toBe(source);
  });
});
