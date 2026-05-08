import { existsSync, mkdirSync, readFileSync, readdirSync, statSync, writeFileSync } from 'node:fs';
import { basename, extname, join, relative, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { gzipSync } from 'node:zlib';
import { performance } from 'node:perf_hooks';

const rootDir = resolve(fileURLToPath(new URL('..', import.meta.url)));
const chunksOnly = process.argv.includes('--chunks-only');
const topChunks = collectTopChunks(join(rootDir, 'dist-web'), 12);

printChunkReport(topChunks);

if (!chunksOnly) {
  const baseline = await collectRuntimeBaseline();
  const report = {
    generatedAt: new Date().toISOString(),
    runtime: {
      node: process.version,
      platform: process.platform,
      arch: process.arch
    },
    operations: baseline,
    topChunks
  };
  const reportPath = join(rootDir, '.planning/validation/performance-baseline.json');
  mkdirSync(join(rootDir, '.planning/validation'), { recursive: true });
  writeFileSync(reportPath, `${JSON.stringify(report, null, 2)}\n`, 'utf8');
  printRuntimeReport(baseline, reportPath);
}

async function collectRuntimeBaseline() {
  const distKicadPath = join(rootDir, 'dist/kicad/index.js');
  const symbolRendererPath = join(rootDir, 'dist/web/render/svg-symbol-renderer.js');
  const schematicRendererPath = join(rootDir, 'dist/web/render/svg-schematic-renderer.js');
  for (const path of [distKicadPath, symbolRendererPath, schematicRendererPath]) {
    if (!existsSync(path)) {
      throw new Error(`Missing built module: ${relative(rootDir, path)}. Run npm run build first.`);
    }
  }

  const symbolSource = readFileSync(join(rootDir, 'tlp250.kicad_sym'), 'utf8');
  const schematicSource = readFileSync(join(rootDir, 'MY-STM32/MY-STM32.kicad_sch'), 'utf8');
  const {
    parseKicadSymbolLibrary,
    parseKicadSchematic,
    toSymbolLibraryIR,
    toSchematicIR
  } = await import(toFileUrl(distKicadPath));
  const { renderSymbolLibraryToSvg } = await import(toFileUrl(symbolRendererPath));
  const { renderSchematicToSvg } = await import(toFileUrl(schematicRendererPath));

  const symbolLibrary = parseKicadSymbolLibrary(symbolSource);
  const symbolIR = toSymbolLibraryIR(symbolLibrary);
  const schematicDocument = parseKicadSchematic(schematicSource);
  const schematicIR = toSchematicIR(schematicDocument);

  return [
    measureOperation('symbol parse + IR', 80, () => toSymbolLibraryIR(parseKicadSymbolLibrary(symbolSource))),
    measureOperation('symbol SVG render', 80, () => renderSymbolLibraryToSvg(symbolIR)),
    measureOperation('schematic parse + IR', 40, () => toSchematicIR(parseKicadSchematic(schematicSource))),
    measureOperation('schematic SVG render', 20, () => renderSchematicToSvg(schematicIR, {
      fileName: 'MY-STM32.kicad_sch',
      kicadVersion: '10.0.1'
    }))
  ];
}

function measureOperation(name, iterations, fn) {
  for (let index = 0; index < 5; index += 1) {
    fn();
  }
  const startedAt = performance.now();
  for (let index = 0; index < iterations; index += 1) {
    fn();
  }
  const totalMs = performance.now() - startedAt;
  return {
    name,
    iterations,
    meanMs: round(totalMs / iterations),
    totalMs: round(totalMs)
  };
}

function collectTopChunks(distDir, limit) {
  if (!existsSync(distDir)) {
    return [];
  }
  const files = listFiles(distDir)
    .filter((file) => ['.html', '.css', '.js'].includes(extname(file)))
    .map((file) => {
      const content = readFileSync(file);
      return {
        file: relative(distDir, file),
        label: basename(file),
        bytes: content.byteLength,
        gzipBytes: gzipSync(content).byteLength
      };
    })
    .sort((left, right) => right.bytes - left.bytes)
    .slice(0, limit);

  return files.map((file) => ({
    ...file,
    sizeKb: round(file.bytes / 1024),
    gzipKb: round(file.gzipBytes / 1024)
  }));
}

function listFiles(dir) {
  return readdirSync(dir).flatMap((entry) => {
    const path = join(dir, entry);
    const stat = statSync(path);
    return stat.isDirectory() ? listFiles(path) : [path];
  });
}

function printChunkReport(chunks) {
  console.log('\nWeb bundle top chunks');
  if (chunks.length === 0) {
    console.log('- dist-web not found; run npm run build:web first.');
    return;
  }
  console.table(chunks.map((chunk) => ({
    chunk: chunk.file,
    kb: chunk.sizeKb,
    gzipKb: chunk.gzipKb
  })));
}

function printRuntimeReport(operations, reportPath) {
  console.log('\nKiCad render performance baseline');
  console.table(operations.map((operation) => ({
    operation: operation.name,
    iterations: operation.iterations,
    meanMs: operation.meanMs,
    totalMs: operation.totalMs
  })));
  console.log(`\nBaseline report written: ${relative(rootDir, reportPath)}`);
}

function toFileUrl(path) {
  return pathToFileURL(path).href;
}

function round(value) {
  return Math.round(value * 1000) / 1000;
}
