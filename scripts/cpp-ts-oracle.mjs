#!/usr/bin/env node

import { existsSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const args = new Map();
for (let index = 2; index < process.argv.length; index += 2) {
  args.set(process.argv[index], process.argv[index + 1]);
}

const projectRoot = resolve(fileURLToPath(new URL('..', import.meta.url)));
const cppCli = resolve(projectRoot, args.get('--cpp-cli') ?? 'cpp/build/kicad-symbol-toolkit');
const tsCli = resolve(projectRoot, args.get('--ts-cli') ?? 'apps/cli/dist/cli.js');
const fixtures = ['tlp250.kicad_sym', 'MY-STM32/MY-STM32.kicad_sch', '74xGxx'];

if (!existsSync(cppCli)) {
  console.log(JSON.stringify({
    ok: false,
    skipped: true,
    reason: `C++ CLI not found: ${cppCli}`
  }, null, 2));
  process.exit(0);
}

if (!existsSync(tsCli)) {
  console.log(JSON.stringify({
    ok: false,
    skipped: true,
    reason: `TypeScript CLI not found: ${tsCli}`
  }, null, 2));
  process.exit(0);
}

const comparisons = fixtures.map((fixture) => compareFixture(fixture));
const ok = comparisons.every((comparison) => comparison.ok);
console.log(JSON.stringify({ ok, comparisons }, null, 2));
process.exit(ok ? 0 : 1);

function compareFixture(fixture) {
  const input = resolve(projectRoot, fixture);
  const ts = runJson('node', [tsCli, 'inspect', '--input', input]);
  const cpp = runJson(cppCli, ['inspect', '--input', input]);
  return {
    fixture,
    ok: ts.ok && cpp.ok && ts.json.ok === cpp.json.ok && ts.json.formatId === cpp.json.formatId && ts.json.kind === cpp.json.kind,
    ts: summarize(ts),
    cpp: summarize(cpp)
  };
}

function runJson(command, commandArgs) {
  const result = spawnSync(command, commandArgs, {
    cwd: projectRoot,
    encoding: 'utf8'
  });
  try {
    return {
      ok: result.status === 0,
      status: result.status,
      json: JSON.parse(result.stdout)
    };
  } catch (error) {
    return {
      ok: false,
      status: result.status,
      json: {},
      error: error instanceof Error ? error.message : String(error),
      stdout: result.stdout,
      stderr: result.stderr
    };
  }
}

function summarize(result) {
  return {
    ok: result.json.ok,
    status: result.status,
    formatId: result.json.formatId,
    kind: result.json.kind,
    diagnosticCount: result.json.diagnostics?.length ?? 0
  };
}
