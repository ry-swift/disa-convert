import { Worker, type ResourceLimits } from 'node:worker_threads';
import { availableParallelism } from 'node:os';
import { runKicadWorkerTask, type KicadWorkerResult, type KicadWorkerTask } from './worker-core.js';
import type { KicadApiDiagnostic, KicadParseProviderCapabilities } from '../kicad/index.js';

export interface KicadWorkerPoolOptions {
  readonly maxWorkers?: number;
  readonly timeoutMs?: number;
  readonly resourceLimits?: ResourceLimits;
  readonly inline?: boolean;
  readonly workerUrl?: URL;
}

interface QueuedTask {
  readonly task: KicadWorkerTask;
  readonly resolve: (result: KicadWorkerResult) => void;
  readonly reject: (error: unknown) => void;
}

const failedWorkerCapabilities: KicadParseProviderCapabilities = {
  parseSymbolLibrary: false,
  parseSchematic: false,
  serializeSymbolLibrary: false,
  serializeSchematic: false,
  preserveUnknownNodes: false,
  sourcePreservingRoundTrip: false,
  validationOracle: false,
  productionDefault: false,
  maturity: 'partial'
};

export class KicadWorkerPool {
  private readonly maxWorkers: number;
  private readonly timeoutMs: number;
  private readonly resourceLimits: ResourceLimits;
  private readonly inline: boolean;
  private readonly workerUrl: URL;
  private readonly queue: QueuedTask[] = [];
  private activeWorkers = 0;

  constructor(options: KicadWorkerPoolOptions = {}) {
    this.maxWorkers = Math.max(1, options.maxWorkers ?? Math.max(1, Math.min(4, availableParallelism())));
    this.timeoutMs = options.timeoutMs ?? 10_000;
    this.resourceLimits = options.resourceLimits ?? {
      maxOldGenerationSizeMb: 128,
      maxYoungGenerationSizeMb: 32,
      stackSizeMb: 8
    };
    this.inline = options.inline ?? false;
    this.workerUrl = options.workerUrl ?? new URL('./worker-thread.js', import.meta.url);
  }

  run(task: KicadWorkerTask): Promise<KicadWorkerResult> {
    if (this.inline) {
      return Promise.resolve(runKicadWorkerTask(task));
    }

    return new Promise((resolve, reject) => {
      this.queue.push({ task, resolve, reject });
      this.pump();
    });
  }

  private pump(): void {
    while (this.activeWorkers < this.maxWorkers && this.queue.length > 0) {
      const item = this.queue.shift();
      if (!item) {
        return;
      }
      this.activeWorkers += 1;
      this.runInWorker(item.task)
        .then(item.resolve, item.reject)
        .finally(() => {
          this.activeWorkers -= 1;
          this.pump();
        });
    }
  }

  private runInWorker(task: KicadWorkerTask): Promise<KicadWorkerResult> {
    return new Promise((resolve, reject) => {
      const worker = new Worker(this.workerUrl, {
        workerData: task,
        resourceLimits: this.resourceLimits
      });
      let settled = false;
      const timer = setTimeout(() => {
        if (settled) {
          return;
        }
        settled = true;
        void worker.terminate();
        resolve(workerFailureResult('KICAD_WORKER_TIMEOUT', `KiCad worker timed out after ${this.timeoutMs} ms.`));
      }, this.timeoutMs);

      worker.once('message', (result: KicadWorkerResult) => {
        if (settled) {
          return;
        }
        settled = true;
        clearTimeout(timer);
        resolve(result);
      });

      worker.once('error', (error) => {
        if (settled) {
          return;
        }
        settled = true;
        clearTimeout(timer);
        reject(error);
      });

      worker.once('exit', (code) => {
        if (settled) {
          return;
        }
        settled = true;
        clearTimeout(timer);
        if (code === 0) {
          resolve(workerFailureResult('KICAD_WORKER_EMPTY_RESULT', 'KiCad worker exited without a result.'));
        } else {
          resolve(workerFailureResult('KICAD_WORKER_EXITED', `KiCad worker exited with code ${code}.`));
        }
      });
    });
  }
}

function workerFailureResult(code: string, message: string): KicadWorkerResult {
  const diagnostic: KicadApiDiagnostic = {
    severity: 'blocking',
    code,
    category: 'environment',
    message
  };
  return {
    ok: false,
    parseProviderId: 'current-typescript',
    capabilities: failedWorkerCapabilities,
    diagnostics: [diagnostic]
  };
}

