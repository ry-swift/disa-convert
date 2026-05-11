import { existsSync, mkdirSync, readFileSync, readdirSync, statSync, writeFileSync } from 'node:fs';
import { basename, extname, join, relative, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { gzipSync } from 'node:zlib';
import { performance } from 'node:perf_hooks';

const rootDir = resolve(fileURLToPath(new URL('..', import.meta.url)));
const chunksOnly = process.argv.includes('--chunks-only');
const firstScreenJsGzipBudgetKb = Number(process.env.FIRST_SCREEN_JS_GZIP_BUDGET_KB ?? 220);
const productionGate = collectProductionOutputGate();
const topChunks = collectTopChunks(join(rootDir, 'dist-web'), 12);

printProductionGate(productionGate);
printChunkReport(topChunks);
assertProductionGate(productionGate);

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
    productionGate,
    topChunks
  };
  const reportPath = join(rootDir, '.planning/validation/performance-baseline.json');
  mkdirSync(join(rootDir, '.planning/validation'), { recursive: true });
  writeFileSync(reportPath, `${JSON.stringify(report, null, 2)}\n`, 'utf8');
  printRuntimeReport(baseline, reportPath);
}

function collectProductionOutputGate() {
  const outputDirs = [
    'packages/sexpr/dist',
    'packages/sexpr/dist-cjs',
    'packages/kicad-core/dist',
    'packages/kicad-core/dist-cjs',
    'packages/kicad-symbol/dist',
    'packages/kicad-symbol/dist-cjs',
    'packages/kicad-schematic/dist',
    'packages/kicad-schematic/dist-cjs',
    'packages/sdk/dist',
    'packages/sdk/dist-cjs',
    'apps/cli/dist',
    'dist-api',
    'dist-web'
  ];
  const existingOutputDirs = outputDirs
    .map((dir) => join(rootDir, dir))
    .filter((dir) => existsSync(dir));
  const outputFiles = existingOutputDirs.flatMap(listFiles);
  const sourceMapFiles = outputFiles
    .filter((file) => file.endsWith('.map'))
    .map((file) => relative(rootDir, file));
  const sourceMappingUrlFiles = outputFiles
    .filter((file) => ['.js', '.css', '.html'].includes(extname(file)))
    .filter((file) => readFileSync(file, 'utf8').includes('sourceMappingURL'))
    .map((file) => relative(rootDir, file));
  const preloadGate = collectInitialPreloadGate(join(rootDir, 'dist-web/index.html'));

  return {
    outputDirs: existingOutputDirs.map((dir) => relative(rootDir, dir)),
    sourceMapFiles,
    sourceMappingUrlFiles,
    initialPreload: preloadGate
  };
}

function collectInitialPreloadGate(indexPath) {
  if (!existsSync(indexPath)) {
    return {
      indexHtml: relative(rootDir, indexPath),
      jsFiles: [],
      gzipKb: 0,
      budgetKb: firstScreenJsGzipBudgetKb,
      forbiddenPreloads: []
    };
  }

  const html = readFileSync(indexPath, 'utf8');
  const scriptSources = [...html.matchAll(/<script\b[^>]*\bsrc="([^"]+\.js)"[^>]*>/gu)]
    .map((match) => match[1]);
  const modulePreloads = [...html.matchAll(/<link\b[^>]*\brel="modulepreload"[^>]*\bhref="([^"]+\.js)"[^>]*>/gu)]
    .map((match) => match[1]);
  const jsFiles = [...new Set([...scriptSources, ...modulePreloads])]
    .map((href) => href.replace(/^\//u, ''))
    .map((href) => join(rootDir, 'dist-web', href.replace(/^assets\//u, 'assets/')))
    .filter((file) => existsSync(file));
  const forbiddenPreloads = modulePreloads.filter((href) =>
    /(?:pixi|newstroke-glyphs|interop-vendors)-[^/]+\.js$/u.test(href)
  );
  const gzipBytes = jsFiles.reduce((total, file) => total + gzipSync(readFileSync(file)).byteLength, 0);

  return {
    indexHtml: relative(rootDir, indexPath),
    jsFiles: jsFiles.map((file) => relative(join(rootDir, 'dist-web'), file)),
    gzipKb: round(gzipBytes / 1024),
    budgetKb: firstScreenJsGzipBudgetKb,
    forbiddenPreloads
  };
}

function printProductionGate(gate) {
  console.log('\nProduction output gate');
  console.table([{
    outputs: gate.outputDirs.join(', ') || '(none)',
    sourceMaps: gate.sourceMapFiles.length,
    sourceMappingUrls: gate.sourceMappingUrlFiles.length,
    firstScreenJsGzipKb: gate.initialPreload.gzipKb,
    budgetKb: gate.initialPreload.budgetKb,
    forbiddenPreloads: gate.initialPreload.forbiddenPreloads.length
  }]);
}

function assertProductionGate(gate) {
  const failures = [];
  if (gate.sourceMapFiles.length > 0) {
    failures.push(`生产产物仍包含 sourcemap 文件：${gate.sourceMapFiles.slice(0, 12).join(', ')}`);
  }
  if (gate.sourceMappingUrlFiles.length > 0) {
    failures.push(`生产产物仍包含 sourceMappingURL 引用：${gate.sourceMappingUrlFiles.slice(0, 12).join(', ')}`);
  }
  if (gate.initialPreload.forbiddenPreloads.length > 0) {
    failures.push(`dist-web/index.html 预加载了重 chunk：${gate.initialPreload.forbiddenPreloads.join(', ')}`);
  }
  if (gate.initialPreload.gzipKb > gate.initialPreload.budgetKb) {
    failures.push(`首屏 JS gzip ${gate.initialPreload.gzipKb}KB 超过预算 ${gate.initialPreload.budgetKb}KB`);
  }
  if (failures.length > 0) {
    throw new Error(failures.join('\n'));
  }
}

async function collectRuntimeBaseline() {
  const distSymbolPath = join(rootDir, 'packages/kicad-symbol/dist/index.js');
  const distSchematicPath = join(rootDir, 'packages/kicad-schematic/dist/index.js');
  const symbolRendererPath = join(rootDir, 'dist-web-modules/web/renderers/svg-symbol-renderer.js');
  const schematicRendererPath = join(rootDir, 'dist-web-modules/web/renderers/svg-schematic-renderer.js');
  for (const path of [distSymbolPath, distSchematicPath, symbolRendererPath, schematicRendererPath]) {
    if (!existsSync(path)) {
      throw new Error(`Missing built module: ${relative(rootDir, path)}. Run npm run perf:baseline first.`);
    }
  }

  const symbolSource = readFileSync(join(rootDir, 'tlp250.kicad_sym'), 'utf8');
  const schematicSource = readFileSync(join(rootDir, 'MY-STM32/MY-STM32.kicad_sch'), 'utf8');
  const {
    parseKicadSymbolLibrary,
    toSymbolLibraryIR
  } = await import(toFileUrl(distSymbolPath));
  const {
    parseKicadSchematic,
    toSchematicIR
  } = await import(toFileUrl(distSchematicPath));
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
