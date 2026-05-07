import { execFileSync } from 'node:child_process';
import { mkdtempSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const defaultKicadCli = '/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli';
const kicadCli = process.env.KICAD_CLI ?? defaultKicadCli;
const schematicPath = resolve(projectRoot, 'MY-STM32/MY-STM32.kicad_sch');
const goldenDir = resolve(projectRoot, 'tests/fixtures/kicad-golden');
const goldenPath = resolve(goldenDir, 'MY-STM32.svg');
const tempDir = mkdtempSync(join(tmpdir(), 'kicad-schematic-golden-'));

try {
  execFileSync(kicadCli, [
    'sch',
    'export',
    'svg',
    '--no-background-color',
    '--output',
    tempDir,
    schematicPath
  ], {
    cwd: projectRoot,
    stdio: 'inherit'
  });

  const rawSvg = readFileSync(resolve(tempDir, 'MY-STM32.svg'), 'utf8');
  const normalizedSvg = normalizeKiCadSvg(rawSvg);

  mkdirSync(goldenDir, { recursive: true });
  writeFileSync(goldenPath, normalizedSvg, 'utf8');
  console.log(`KiCad schematic golden updated: ${goldenPath}`);
} finally {
  rmSync(tempDir, { recursive: true, force: true });
}

function normalizeKiCadSvg(svg) {
  return svg
    .replace(/\r\n/gu, '\n')
    .replace(
      /<title>SVG Image created as ([^<]*?) date [^<]*<\/title>/u,
      '<title>SVG Image created as $1 date <normalized></title>'
    );
}
