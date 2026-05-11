import { parentPort, workerData } from 'node:worker_threads';
import { runKicadWorkerTask, type KicadWorkerTask } from './worker-core.js';

if (!parentPort) {
  throw new Error('kicad worker must run inside a worker_threads Worker.');
}

try {
  parentPort.postMessage(runKicadWorkerTask(workerData as KicadWorkerTask));
} catch (error) {
  parentPort.postMessage({
    ok: false,
    parseProviderId: 'current-typescript',
    capabilities: {
      parseSymbolLibrary: false,
      parseSchematic: false,
      serializeSymbolLibrary: false,
      serializeSchematic: false,
      preserveUnknownNodes: false,
      sourcePreservingRoundTrip: false,
      validationOracle: false,
      productionDefault: false,
      maturity: 'partial'
    },
    diagnostics: [{
      severity: 'blocking',
      code: 'KICAD_WORKER_UNCAUGHT_ERROR',
      category: 'environment',
      message: error instanceof Error ? error.message : String(error)
    }]
  });
}

