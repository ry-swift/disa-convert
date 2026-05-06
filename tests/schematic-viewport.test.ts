import { describe, expect, it } from 'vitest';
import {
  clampSchematicScale,
  createInitialSchematicViewport,
  panSchematicViewport,
  zoomSchematicViewport
} from '../src/web/pixi/schematic-viewport.js';

describe('schematic viewport helpers', () => {
  it('fits schematic bounds into available screen space', () => {
    const state = createInitialSchematicViewport(
      { minX: 0, minY: 0, maxX: 100, maxY: 50 },
      { width: 500, height: 300 }
    );

    expect(state.scale).toBeGreaterThan(0);
    expect(state.scale).toBeLessThanOrEqual(3.6);
    expect(state.offsetX).toBe(0);
    expect(state.offsetY).toBe(0);
  });

  it('pans by returning a new viewport state', () => {
    const state = { scale: 2, offsetX: 0, offsetY: 0 };
    const next = panSchematicViewport(state, { x: 12, y: -4 });

    expect(next).not.toBe(state);
    expect(next).toEqual({ scale: 2, offsetX: 12, offsetY: -4 });
  });

  it('zooms around an anchor and clamps scale', () => {
    const state = { scale: 1, offsetX: 0, offsetY: 0 };
    const zoomed = zoomSchematicViewport(state, { x: 100, y: 50 }, 2);

    expect(zoomed).not.toBe(state);
    expect(zoomed.scale).toBe(2);
    expect(clampSchematicScale(0.01)).toBe(0.2);
    expect(clampSchematicScale(1000)).toBe(96);
  });
});
