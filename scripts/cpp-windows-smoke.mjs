import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import process from 'node:process';
import { fileURLToPath } from 'node:url';

const projectRoot = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = parseArgs(process.argv.slice(2));
const exePath = resolveProjectPath(args.exe ?? process.env.KICAD_SYMBOL_TOOLKIT_EXE ?? 'dist-cpp/kicad-symbol-toolkit-win-x64.exe');
const reportPath = resolveProjectPath(args.report ?? '.planning/validation/windows-cpp-smoke-report.json');
const platform = { os: process.platform, arch: process.arch };
const plannedStageNames = [
  'help',
  'version',
  'tlp250 inspect',
  'tlp250 kicad export',
  '4xxx inspect',
  '4xxx gsch export',
  '74xGxx inspect',
  '74xGxx symbol json',
  'DISA JSON inspect',
  'DISA JSON to KiCad symbol',
  'DISA XML inspect',
  'DISA XML to KiCad symbol',
  'MY-STM32 schematic inspect',
  'MY-STM32 native schematic',
  'unsupported export exits 1',
  'unknown argument exits 2',
  'missing input exits 3'
];

mkdirSync(dirname(reportPath), { recursive: true });

if (args.help) {
  console.log('Usage: node scripts/cpp-windows-smoke.mjs [--exe <path>] [--report <path>] [--require-windows]');
  console.log('Defaults: --exe dist-cpp/kicad-symbol-toolkit-win-x64.exe --report .planning/validation/windows-cpp-smoke-report.json');
  process.exit(0);
}

if (process.platform !== 'win32' || process.arch !== 'x64') {
  const status = args.requireWindows ? 'fail' : 'skipped';
  const message = `Windows x64 smoke requires win32/x64; current host is ${process.platform}/${process.arch}.`;
  writeReport({
    status,
    message,
    stageCount: 0,
    passedCount: 0,
    stages: []
  });
  console.log(`${status}: ${message}`);
  process.exit(args.requireWindows ? 1 : 0);
}

if (!existsSync(exePath)) {
  writeReport({
    status: 'fail',
    message: `Native C++ Windows exe not found: ${exePath}`,
    stageCount: 0,
    passedCount: 0,
    stages: []
  });
  console.error(`fail: Native C++ Windows exe not found: ${exePath}`);
  process.exit(1);
}

const outputDir = mkdtempSync(join(tmpdir(), 'kicad-cpp-win-smoke-'));

try {
  const stages = await runWindowsStages(outputDir);
  const status = stages.every((stage) => stage.status === 'pass') ? 'pass' : 'fail';
  writeReport({
    status,
    message: status === 'pass' ? 'Windows C++ smoke passed.' : 'One or more Windows C++ smoke stages failed.',
    stageCount: stages.length,
    passedCount: stages.filter((stage) => stage.status === 'pass').length,
    stages
  });
  console.log(status);
  console.log(`Windows C++ smoke report written: ${reportPath}`);
  process.exit(status === 'pass' ? 0 : 1);
} finally {
  rmSync(outputDir, { recursive: true, force: true });
}

async function runWindowsStages(outputDir) {
  const stageCases = [
    jsonStage('help', ['--help'], 0, true, { expectedCommand: 'help' }),
    jsonStage('version', ['--version'], 0, true, { expectedCommand: 'version' }),
    jsonStage('tlp250 inspect', ['inspect', '--input', 'tlp250.kicad_sym'], 0, true, {
      formatId: 'kicad-symbol-lib',
      kind: 'symbol-library'
    }),
    convertStage('tlp250 kicad export', outputDir, 'tlp250.kicad_sym', 'kicad-symbol-lib', 'tlp250', {
      formatId: 'kicad-symbol-lib',
      kind: 'symbol-library'
    }),
    jsonStage('4xxx inspect', ['inspect', '--input', '4xxx'], 0, true, {
      formatId: 'gsch-symbol-lib',
      kind: 'symbol-library'
    }),
    convertStage('4xxx gsch export', outputDir, '4xxx', 'gsch-symbol-lib', '4xxx', {
      formatId: 'gsch-symbol-lib',
      kind: 'symbol-library',
      extraArgs: ['--input-format', 'gsch-symbol-lib']
    }),
    jsonStage('74xGxx inspect', ['inspect', '--input', '74xGxx'], 0, true, {
      formatId: 'gsch-symbol-lib',
      kind: 'symbol-library'
    }),
    convertStage('74xGxx symbol json', outputDir, '74xGxx', 'symbol-ir-json', '74xGxx', {
      formatId: 'gsch-symbol-lib',
      kind: 'symbol-library',
      extraArgs: ['--input-format', 'gsch-symbol-lib']
    }),
    jsonStage('DISA JSON inspect', ['inspect', '--input', 'video_schlib_VCC.json.dsym', '--input-format', 'disa-json-dsym'], 0, true, {
      formatId: 'disa-json-dsym',
      kind: 'symbol-library'
    }),
    convertStage('DISA JSON to KiCad symbol', outputDir, 'video_schlib_VCC.json.dsym', 'kicad-symbol-lib', 'video_schlib_VCC', {
      formatId: 'disa-json-dsym',
      kind: 'symbol-library',
      extraArgs: ['--input-format', 'disa-json-dsym']
    }),
    jsonStage('DISA XML inspect', ['inspect', '--input', 'video_schlib_VCC.xml.dsym', '--input-format', 'disa-xml-dsym'], 0, true, {
      formatId: 'disa-xml-dsym',
      kind: 'symbol-library'
    }),
    convertStage('DISA XML to KiCad symbol', outputDir, 'video_schlib_VCC.xml.dsym', 'kicad-symbol-lib', 'video_schlib_VCC', {
      formatId: 'disa-xml-dsym',
      kind: 'symbol-library',
      extraArgs: ['--input-format', 'disa-xml-dsym']
    }),
    jsonStage('MY-STM32 schematic inspect', ['inspect', '--input', 'MY-STM32/MY-STM32.kicad_sch'], 0, true, {
      formatId: 'kicad-schematic',
      kind: 'schematic'
    }),
    convertStage('MY-STM32 native schematic', outputDir, 'MY-STM32/MY-STM32.kicad_sch', 'kicad-schematic', 'MY-STM32', {
      formatId: 'kicad-schematic',
      kind: 'schematic'
    }),
    jsonStage('unsupported export exits 1', ['convert', '--input', 'tlp250.kicad_sym', '--format', 'unsupported-format'], 1, false),
    jsonStage('unknown argument exits 2', ['inspect', '--unknown-option'], 2, false),
    jsonStage('missing input exits 3', ['inspect', '--input', '__phase30_missing__.kicad_sym'], 3, false)
  ];

  const results = [];
  for (const stage of stageCases) {
    results.push(await runStage(stage));
  }
  return results;
}

function jsonStage(name, command, expectedExitCode, expectedOk, expectations = {}) {
  return {
    name,
    command,
    expectedExitCode,
    expectedOk,
    expectOutputFiles: false,
    ...expectations
  };
}

function convertStage(name, outputDir, fixture, format, filename, expectations) {
  return {
    name,
    command: [
      'convert',
      '--input',
      fixture,
      ...(expectations.extraArgs ?? []),
      '--format',
      format,
      '--filename',
      filename,
      '--output',
      outputDir
    ],
    expectedExitCode: 0,
    expectedOk: true,
    expectedOutputFormat: format,
    expectOutputFiles: true,
    ...expectations
  };
}

async function runStage(stage) {
  const invocation = await runExe(stage.command);
  const parsed = parseStdoutJson(invocation.stdout);
  const outputChecks = checkOutputFiles(parsed.json?.outputFiles ?? []);
  const failures = [
    invocation.error,
    invocation.exitCode !== stage.expectedExitCode
      ? `process exit ${invocation.exitCode} != expected ${stage.expectedExitCode}`
      : null,
    !parsed.ok ? parsed.error : null,
    parsed.json?.exitCode !== stage.expectedExitCode
      ? `json exitCode ${parsed.json?.exitCode} != expected ${stage.expectedExitCode}`
      : null,
    parsed.json?.ok !== stage.expectedOk
      ? `json ok ${parsed.json?.ok} != expected ${stage.expectedOk}`
      : null,
    stage.expectedCommand && parsed.json?.command !== stage.expectedCommand
      ? `json command ${parsed.json?.command} != expected ${stage.expectedCommand}`
      : null,
    stage.formatId && parsed.json?.formatId !== stage.formatId
      ? `formatId ${parsed.json?.formatId} != expected ${stage.formatId}`
      : null,
    stage.kind && parsed.json?.kind !== stage.kind
      ? `kind ${parsed.json?.kind} != expected ${stage.kind}`
      : null,
    stage.expectedOutputFormat && !outputFormats(parsed.json).includes(stage.expectedOutputFormat)
      ? `missing output/artifact format ${stage.expectedOutputFormat}`
      : null,
    stage.expectOutputFiles && outputChecks.some((check) => check.status !== 'pass')
      ? 'one or more output files are missing or empty'
      : null
  ].filter(Boolean);

  return {
    name: stage.name,
    status: failures.length === 0 ? 'pass' : 'fail',
    command: summarizeCommand(stage.command),
    expectedExitCode: stage.expectedExitCode,
    actualExitCode: invocation.exitCode,
    jsonExitCode: parsed.json?.exitCode,
    ok: parsed.json?.ok,
    formatId: parsed.json?.formatId,
    kind: parsed.json?.kind,
    artifactFormats: (parsed.json?.artifacts ?? []).map((artifact) => artifact.formatId),
    outputFiles: summarizeOutputFiles(parsed.json?.outputFiles ?? [], outputChecks),
    blockingDiagnosticCount: parsed.json?.metrics?.blockingDiagnosticCount ?? 0,
    diagnostics: summarizeDiagnostics(parsed.json?.diagnostics ?? []),
    stderr: invocation.stderr.trim(),
    failures
  };
}

async function runExe(command) {
  const child = spawn(exePath, command, {
    cwd: projectRoot,
    stdio: ['ignore', 'pipe', 'pipe'],
    windowsHide: true
  });
  const stdoutChunks = [];
  const stderrChunks = [];
  const timeoutMs = 30000;
  let timedOut = false;
  const timer = setTimeout(() => {
    timedOut = true;
    child.kill('SIGKILL');
  }, timeoutMs);

  child.stdout.on('data', (chunk) => stdoutChunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk)));
  child.stderr.on('data', (chunk) => stderrChunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk)));

  try {
    const exitCode = await new Promise((resolvePromise) => {
      child.once('error', (error) => {
        resolvePromise({ error: error.message, code: null });
      });
      child.once('close', (code, signal) => {
        if (timedOut) {
          resolvePromise({ error: `timed out after ${timeoutMs}ms`, code: null });
          return;
        }
        if (signal) {
          resolvePromise({ error: `terminated by ${signal}`, code: null });
          return;
        }
        resolvePromise({ error: null, code: code ?? 0 });
      });
    });
    return {
      args: command,
      exitCode: exitCode.code,
      error: exitCode.error,
      stdout: Buffer.concat(stdoutChunks).toString('utf8'),
      stderr: Buffer.concat(stderrChunks).toString('utf8')
    };
  } finally {
    clearTimeout(timer);
  }
}

function parseStdoutJson(stdout) {
  try {
    const json = JSON.parse(stdout);
    return { ok: true, json };
  } catch (error) {
    return {
      ok: false,
      json: null,
      error: error instanceof Error ? error.message : String(error)
    };
  }
}

function outputFormats(json) {
  return [
    ...(json?.artifacts ?? []).map((artifact) => artifact.formatId),
    ...(json?.outputFiles ?? []).map((file) => typeof file === 'string' ? undefined : file.formatId)
  ].filter(Boolean);
}

function checkOutputFiles(outputFiles) {
  return outputFiles.map((file) => {
    const path = typeof file === 'string' ? resolveProjectPath(file) : file.path;
    const exists = typeof path === 'string' && existsSync(path);
    const stats = exists ? statSync(path) : null;
    return {
      path,
      status: exists && (stats.size > 0 || (stats.isDirectory() && readdirSync(path).length > 0)) ? 'pass' : 'fail',
      sizeBytes: stats?.size ?? 0
    };
  });
}

function summarizeOutputFiles(outputFiles, checks) {
  return outputFiles.map((file, index) => ({
    filename: typeof file === 'string' ? file.split(/[\\/]/u).pop() : file.filename,
    formatId: typeof file === 'string' ? undefined : file.formatId,
    sizeBytes: typeof file === 'string' ? checks[index]?.sizeBytes : file.sizeBytes,
    exists: checks[index]?.status === 'pass'
  }));
}

function summarizeDiagnostics(diagnostics) {
  return diagnostics.map((diagnostic) => ({
    severity: diagnostic.severity,
    code: diagnostic.code,
    category: diagnostic.category
  }));
}

function summarizeCommand(command) {
  return command.map((item) => item.startsWith(projectRoot) ? '<project-path>' : item);
}

function writeReport(partial) {
  const report = {
    schemaVersion: '1.0',
    status: partial.status,
    message: partial.message,
    platform,
    exePath,
    plannedStageCount: plannedStageNames.length,
    plannedStages: plannedStageNames,
    stageCount: partial.stageCount,
    passedCount: partial.passedCount,
    stages: partial.stages
  };
  writeFileSync(reportPath, `${JSON.stringify(report, null, 2)}\n`, 'utf8');
}

function parseArgs(rawArgs) {
  const parsed = {
    exe: undefined,
    report: undefined,
    requireWindows: false,
    help: false
  };

  for (let index = 0; index < rawArgs.length; index += 1) {
    const arg = rawArgs[index];
    switch (arg) {
      case '--':
        break;
      case '--exe':
        parsed.exe = readValue(rawArgs, ++index, arg);
        break;
      case '--report':
        parsed.report = readValue(rawArgs, ++index, arg);
        break;
      case '--require-windows':
        parsed.requireWindows = true;
        break;
      case '--help':
        parsed.help = true;
        break;
      default:
        throw new Error(`Unsupported option: ${arg}`);
    }
  }

  return parsed;
}

function readValue(argv, index, option) {
  const value = argv[index];
  if (!value || value.startsWith('--')) {
    throw new Error(`${option} requires a value.`);
  }
  return value;
}

function resolveProjectPath(path) {
  return resolve(projectRoot, path);
}
