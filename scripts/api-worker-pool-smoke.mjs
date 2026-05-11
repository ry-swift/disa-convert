import { existsSync, readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { pathToFileURL, fileURLToPath } from 'node:url';

const projectRoot = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const workerPoolPath = resolve(projectRoot, 'dist-api/api/worker-pool.js');
const fixturePath = resolve(projectRoot, 'tlp250.kicad_sym');

if (!existsSync(workerPoolPath)) {
  throw new Error('Missing dist-api worker pool. Run npm run build:api first.');
}

const { KicadWorkerPool } = await import(pathToFileURL(workerPoolPath).href);
const source = readFileSync(fixturePath, 'utf8');
const pool = new KicadWorkerPool({ maxWorkers: 1, timeoutMs: 5_000 });

try {
  const result = await pool.run({
    kind: 'import',
    request: {
      source,
      fileName: 'tlp250.kicad_sym'
    }
  });

  if (!result.ok) {
    const message = result.diagnostics[0]?.message ?? 'KiCad worker pool smoke failed.';
    throw new Error(message);
  }

  console.log(JSON.stringify({
    ok: true,
    provider: result.parseProviderId,
    diagnostics: result.diagnostics.length
  }));
} finally {
  await pool.close();
}
