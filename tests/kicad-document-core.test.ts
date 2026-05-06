import { describe, expect, it } from 'vitest';
import {
  collectUnknownEntries,
  directChildLists,
  isList,
  optionalBooleanChild,
  parseColor,
  parseUuid
} from '../src/kicad/cst-utils.js';
import { parseSExprDocument } from '../src/index.js';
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

describe('KiCad document core CST helpers', () => {
  it('parses UUID, RGBA color, direct children, booleans and unknown entry heads', () => {
    const root = parseRootList(`
      (node
        (uuid "9f2b2d32-5e28-4f74-9a09-f8d6b6e5d76a")
        (color 1 2 3 4)
        (enabled yes)
        (property "Reference" "U1")
        (property "Value" "STM32")
        (future_token (nested yes)))
    `);

    expect(parseUuid(root)).toBe('9f2b2d32-5e28-4f74-9a09-f8d6b6e5d76a');
    expect(parseColor(root)).toEqual([1, 2, 3, 4]);
    expect(directChildLists(root, 'property')).toHaveLength(2);
    expect(optionalBooleanChild(root, 'enabled')).toBe(true);
    expect(collectUnknownEntries(root, new Set(['uuid', 'color', 'enabled', 'property'])).map((entry) => entry.head)).toEqual([
      'future_token'
    ]);
  });

  it('keeps malformed optional helper fields non-throwing', () => {
    const root = parseRootList(`
      (node
        (uuid)
        (color red green)
        (enabled maybe))
    `);

    expect(() => parseUuid(root)).not.toThrow();
    expect(parseUuid(root)).toBeUndefined();
    expect(parseColor(root)).toEqual([]);
    expect(optionalBooleanChild(root, 'enabled')).toBeUndefined();
  });
});

function parseRootList(source: string) {
  const expression = parseSExprDocument(source).expressions[0];
  if (!isList(expression)) {
    throw new Error('Fixture must contain one root list');
  }
  return expression;
}
