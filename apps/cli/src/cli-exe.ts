import process from 'node:process';
import { runKicadCli } from './cli-runner.js';

function errorMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

runKicadCli().then((exitCode) => {
  process.exitCode = exitCode;
}).catch((error: unknown) => {
  process.stderr.write(`${errorMessage(error)}\n`);
  process.exitCode = 3;
});
