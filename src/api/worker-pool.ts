import type { ResourceLimits } from 'node:worker_threads';
import { availableParallelism } from 'node:os';
import { Piscina } from 'piscina';
import {
  createKicadWorkerFailureResult,
  runKicadWorkerTask,
  type KicadWorkerResult,
  type KicadWorkerTask
} from './worker-core.js';

export interface KicadWorkerPoolOptions {
  readonly maxWorkers?: number;
  readonly timeoutMs?: number;
  readonly resourceLimits?: ResourceLimits;
  readonly inline?: boolean;
  readonly workerUrl?: URL;
}

export class KicadWorkerPool {
  private readonly maxWorkers: number;
  private readonly timeoutMs: number;
  private readonly resourceLimits: ResourceLimits;
  private readonly inline: boolean;
  private readonly workerUrl: URL;
  private readonly pool?: Piscina<KicadWorkerTask, KicadWorkerResult>;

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

    if (!this.inline) {
      this.pool = new Piscina<KicadWorkerTask, KicadWorkerResult>({
        filename: this.workerUrl.href,
        minThreads: 0,
        maxThreads: this.maxWorkers,
        idleTimeout: 1_000,
        resourceLimits: this.resourceLimits
      });
    }
  }

  async run(task: KicadWorkerTask): Promise<KicadWorkerResult> {
    if (this.inline) {
      return Promise.resolve(runKicadWorkerTask(task));
    }

    if (!this.pool) {
      return createKicadWorkerFailureResult('KICAD_WORKER_POOL_UNAVAILABLE', 'KiCad worker pool is unavailable.');
    }

    const controller = new AbortController();
    let timedOut = false;
    const timer = setTimeout(() => {
      timedOut = true;
      controller.abort();
    }, this.timeoutMs);

    try {
      return await this.pool.run(task, { signal: controller.signal });
    } catch (error) {
      if (timedOut || isAbortError(error)) {
        return createKicadWorkerFailureResult('KICAD_WORKER_TIMEOUT', `KiCad worker timed out after ${this.timeoutMs} ms.`);
      }
      throw error;
    } finally {
      clearTimeout(timer);
    }
  }

  async close(): Promise<void> {
    await this.pool?.close({ force: true });
  }
}

function isAbortError(error: unknown): boolean {
  return error instanceof Error && (error.name === 'AbortError' || error.message.toLowerCase().includes('abort'));
}
