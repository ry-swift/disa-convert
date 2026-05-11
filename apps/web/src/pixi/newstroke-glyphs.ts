const newstrokeGlyphUrl = new URL('./newstroke-glyphs.txt', import.meta.url).href;

export async function loadNewstrokeGlyphs(): Promise<readonly (readonly [number, string])[]> {
  const response = await fetch(newstrokeGlyphUrl);
  if (!response.ok) {
    throw new Error(`NewStroke glyph asset load failed: ${response.status}`);
  }
  return parseNewstrokeGlyphData(await response.text());
}

function parseNewstrokeGlyphData(data: string): readonly (readonly [number, string])[] {
  return data
    .trimEnd()
    .split('\n')
    .map((line) => {
      const separator = line.indexOf('\t');
      return [
        Number.parseInt(line.slice(0, separator), 16),
        line.slice(separator + 1)
      ] as const;
    });
}
