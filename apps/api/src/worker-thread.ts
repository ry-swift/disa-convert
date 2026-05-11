import {
  createKicadWorkerFailureResult,
  runKicadWorkerTask,
  type KicadWorkerResult,
  type KicadWorkerTask
} from './worker-core.js';

export default function runPiscinaKicadWorkerTask(task: KicadWorkerTask): KicadWorkerResult {
  try {
    return runKicadWorkerTask(task);
  } catch (error) {
    return createKicadWorkerFailureResult(
      'KICAD_WORKER_UNCAUGHT_ERROR',
      error instanceof Error ? error.message : String(error)
    );
  }
}
