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
const inspectFixtures = ['tlp250.kicad_sym', 'MY-STM32/MY-STM32.kicad_sch', '74xGxx'];
const symbolMatrix = [
  { name: 'tlp250 inspect', fixture: 'tlp250.kicad_sym', command: ['inspect'] },
  { name: '4xxx inspect', fixture: '4xxx', command: ['inspect'] },
  { name: '74xGxx inspect', fixture: '74xGxx', command: ['inspect'] },
  { name: 'disa json inspect', fixture: 'video_schlib_VCC.json.dsym', inputFormat: 'disa-json-dsym', command: ['inspect'] },
  { name: 'disa xml inspect', fixture: 'video_schlib_VCC.xml.dsym', inputFormat: 'disa-xml-dsym', command: ['inspect'] },
  { name: 'tlp250 symbol json', fixture: 'tlp250.kicad_sym', command: ['convert', '--format', 'symbol-ir-json'] },
  { name: '4xxx symbol json', fixture: '4xxx', command: ['convert', '--format', 'symbol-ir-json'] },
  { name: '74xGxx symbol json', fixture: '74xGxx', command: ['convert', '--format', 'symbol-ir-json'] },
  {
    name: 'disa json symbol json',
    fixture: 'video_schlib_VCC.json.dsym',
    inputFormat: 'disa-json-dsym',
    command: ['convert', '--format', 'symbol-ir-json']
  },
  {
    name: 'disa xml symbol json',
    fixture: 'video_schlib_VCC.xml.dsym',
    inputFormat: 'disa-xml-dsym',
    command: ['convert', '--format', 'symbol-ir-json']
  },
  { name: 'tlp250 kicad export', fixture: 'tlp250.kicad_sym', command: ['convert', '--format', 'kicad-symbol-lib'] },
  { name: '4xxx kicad export', fixture: '4xxx', command: ['convert', '--format', 'kicad-symbol-lib'] },
  { name: '74xGxx gsch export', fixture: '74xGxx', command: ['convert', '--format', 'gsch-symbol-lib'] },
  { name: 'tlp250 disa json export', fixture: 'tlp250.kicad_sym', command: ['convert', '--format', 'disa-json-dsym'] },
  { name: 'tlp250 disa xml export', fixture: 'tlp250.kicad_sym', command: ['convert', '--format', 'disa-xml-dsym'] },
  {
    name: 'disa json kicad export',
    fixture: 'video_schlib_VCC.json.dsym',
    inputFormat: 'disa-json-dsym',
    command: ['convert', '--format', 'kicad-symbol-lib']
  },
  {
    name: 'disa xml kicad export',
    fixture: 'video_schlib_VCC.xml.dsym',
    inputFormat: 'disa-xml-dsym',
    command: ['convert', '--format', 'kicad-symbol-lib']
  }
];
const schematicMatrix = [
  { name: 'MY-STM32 schematic inspect', fixture: 'MY-STM32/MY-STM32.kicad_sch', command: ['inspect'] },
  {
    name: 'MY-STM32 schematic json',
    fixture: 'MY-STM32/MY-STM32.kicad_sch',
    command: ['convert', '--format', 'schematic-ir-json', '--filename', 'MY-STM32']
  },
  {
    name: 'MY-STM32 schematic native',
    fixture: 'MY-STM32/MY-STM32.kicad_sch',
    command: ['convert', '--format', 'kicad-schematic', '--filename', 'MY-STM32']
  }
];

if (!existsSync(cppCli)) {
  console.log(JSON.stringify({ ok: false, skipped: true, reason: `C++ CLI not found: ${cppCli}` }, null, 2));
  process.exit(0);
}

if (!existsSync(tsCli)) {
  console.log(JSON.stringify({ ok: false, skipped: true, reason: `TypeScript CLI not found: ${tsCli}` }, null, 2));
  process.exit(0);
}

const comparisons = inspectFixtures.map((fixture) => compareInspectFixture(fixture));
const symbolComparisons = symbolMatrix.map((testCase) => compareSymbolMatrixCase(testCase));
const schematicComparisons = schematicMatrix.map((testCase) => compareSchematicMatrixCase(testCase));
const ok = comparisons.every((comparison) => comparison.ok) &&
  symbolComparisons.every((comparison) => comparison.ok) &&
  schematicComparisons.every((comparison) => comparison.ok);
console.log(JSON.stringify({ ok, comparisons, symbolMatrix: symbolComparisons, schematicMatrix: schematicComparisons }, null, 2));
process.exit(ok ? 0 : 1);

function compareInspectFixture(fixture) {
  const input = resolve(projectRoot, fixture);
  const ts = runJson('node', [tsCli, 'inspect', '--input', input]);
  const cpp = runJson(cppCli, ['inspect', '--input', input]);
  return {
    fixture,
    ok: sameContract(ts, cpp, { compareSymbolCount: false }),
    ts: summarize(ts),
    cpp: summarize(cpp)
  };
}

function compareSymbolMatrixCase(testCase) {
  const input = resolve(projectRoot, testCase.fixture);
  const commonArgs = [...testCase.command, '--input', input];
  if (testCase.inputFormat) {
    commonArgs.push('--input-format', testCase.inputFormat);
  }
  const ts = runJson('node', [tsCli, ...commonArgs]);
  const cpp = runJson(cppCli, commonArgs);
  return {
    name: testCase.name,
    fixture: testCase.fixture,
    command: commonArgs.filter((item) => item !== input),
    ok: sameContract(ts, cpp, { compareSymbolCount: true, compareArtifactFormats: true }),
    ts: summarize(ts),
    cpp: summarize(cpp)
  };
}

function compareSchematicMatrixCase(testCase) {
  const input = resolve(projectRoot, testCase.fixture);
  const commonArgs = [...testCase.command, '--input', input];
  const ts = runJson('node', [tsCli, ...commonArgs]);
  const cpp = runJson(cppCli, commonArgs);
  return {
    name: testCase.name,
    fixture: testCase.fixture,
    command: commonArgs.filter((item) => item !== input),
    ok: sameContract(ts, cpp, { compareSchematicMetrics: true, compareArtifactFormats: true }),
    ts: summarize(ts),
    cpp: summarize(cpp)
  };
}

function sameContract(ts, cpp, options) {
  if (!ts.ok || !cpp.ok) return false;
  if (ts.json.ok !== cpp.json.ok) return false;
  if (ts.json.exitCode !== cpp.json.exitCode) return false;
  if (ts.json.formatId !== cpp.json.formatId) return false;
  if (ts.json.kind !== cpp.json.kind) return false;
  if (blockingCount(ts.json) !== blockingCount(cpp.json)) return false;
  if (options.compareSymbolCount && symbolCount(ts.json) !== symbolCount(cpp.json)) return false;
  if (options.compareSchematicMetrics && schematicSymbolCount(ts.json) !== schematicSymbolCount(cpp.json)) {
    return false;
  }
  if (options.compareSchematicMetrics && connectionNodeCount(ts.json) !== connectionNodeCount(cpp.json)) {
    return false;
  }
  if (options.compareArtifactFormats && artifactFormats(ts.json).join(',') !== artifactFormats(cpp.json).join(',')) {
    return false;
  }
  return true;
}

function runJson(command, commandArgs) {
  const result = spawnSync(command, commandArgs, {
    cwd: projectRoot,
    encoding: 'utf8',
    maxBuffer: 64 * 1024 * 1024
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
    exitCode: result.json.exitCode,
    formatId: result.json.formatId,
    kind: result.json.kind,
    symbolDefinitionCount: symbolCount(result.json),
    schematicSymbolInstanceCount: schematicSymbolCount(result.json),
    connectionNodeCount: connectionNodeCount(result.json),
    blockingDiagnosticCount: blockingCount(result.json),
    artifactFormats: artifactFormats(result.json),
    error: result.error
  };
}

function symbolCount(json) {
  return json.metrics?.symbolDefinitionCount ?? 0;
}

function schematicSymbolCount(json) {
  return json.metrics?.schematicSymbolInstanceCount ?? 0;
}

function connectionNodeCount(json) {
  return json.metrics?.connectionNodeCount ?? 0;
}

function blockingCount(json) {
  return json.metrics?.blockingDiagnosticCount ?? json.diagnostics?.filter((diagnostic) => diagnostic.severity === 'blocking').length ?? 0;
}

function artifactFormats(json) {
  return (json.artifacts ?? []).map((artifact) => artifact.formatId).sort();
}
