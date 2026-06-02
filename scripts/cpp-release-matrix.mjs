import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import process from 'node:process';
import { fileURLToPath } from 'node:url';

const projectRoot = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = parseArgs(process.argv.slice(2));
const cppCliPath = resolveProjectPath(args.cppCli ?? 'cpp/build/kicad-symbol-toolkit');
const reportPath = resolveProjectPath(args.report ?? '.planning/validation/cpp-release-matrix-report.json');
const outputDir = resolve(projectRoot, 'cpp/build/phase30-release-matrix');

rmSync(outputDir, { recursive: true, force: true });
mkdirSync(outputDir, { recursive: true });
mkdirSync(dirname(reportPath), { recursive: true });

const matrixCases = [
  successCase('tlp250 inspect', ['inspect', '--input', 'tlp250.kicad_sym'], 'kicad-symbol-lib', 'symbol-library'),
  convertCase('tlp250 kicad export', 'tlp250.kicad_sym', 'kicad-symbol-lib', 'tlp250', 'kicad-symbol-lib', 'symbol-library'),
  convertCase('tlp250 symbol json', 'tlp250.kicad_sym', 'symbol-ir-json', 'tlp250', 'kicad-symbol-lib', 'symbol-library'),
  convertCase('tlp250 disa json export', 'tlp250.kicad_sym', 'disa-json-dsym', 'tlp250', 'kicad-symbol-lib', 'symbol-library'),
  convertCase('tlp250 disa xml export', 'tlp250.kicad_sym', 'disa-xml-dsym', 'tlp250', 'kicad-symbol-lib', 'symbol-library'),
  successCase('4xxx inspect', ['inspect', '--input', '4xxx'], 'gsch-symbol-lib', 'symbol-library'),
  convertCase('4xxx gsch export', '4xxx', 'gsch-symbol-lib', '4xxx', 'gsch-symbol-lib', 'symbol-library', ['--input-format', 'gsch-symbol-lib']),
  convertCase('4xxx kicad export', '4xxx', 'kicad-symbol-lib', '4xxx', 'gsch-symbol-lib', 'symbol-library', ['--input-format', 'gsch-symbol-lib']),
  successCase('74xGxx inspect', ['inspect', '--input', '74xGxx'], 'gsch-symbol-lib', 'symbol-library'),
  convertCase('74xGxx gsch export', '74xGxx', 'gsch-symbol-lib', '74xGxx', 'gsch-symbol-lib', 'symbol-library', ['--input-format', 'gsch-symbol-lib']),
  convertCase('74xGxx symbol json', '74xGxx', 'symbol-ir-json', '74xGxx', 'gsch-symbol-lib', 'symbol-library', ['--input-format', 'gsch-symbol-lib']),
  successCase('DISA JSON inspect', ['inspect', '--input', 'video_schlib_VCC.json.dsym', '--input-format', 'disa-json-dsym'], 'disa-json-dsym', 'symbol-library'),
  convertCase('DISA JSON to KiCad symbol', 'video_schlib_VCC.json.dsym', 'kicad-symbol-lib', 'video_schlib_VCC', 'disa-json-dsym', 'symbol-library', ['--input-format', 'disa-json-dsym']),
  successCase('DISA XML inspect', ['inspect', '--input', 'video_schlib_VCC.xml.dsym', '--input-format', 'disa-xml-dsym'], 'disa-xml-dsym', 'symbol-library'),
  convertCase('DISA XML to KiCad symbol', 'video_schlib_VCC.xml.dsym', 'kicad-symbol-lib', 'video_schlib_VCC', 'disa-xml-dsym', 'symbol-library', ['--input-format', 'disa-xml-dsym']),
  successCase('MY-STM32 schematic inspect', ['inspect', '--input', 'MY-STM32/MY-STM32.kicad_sch'], 'kicad-schematic', 'schematic'),
  convertCase('MY-STM32 schematic json', 'MY-STM32/MY-STM32.kicad_sch', 'schematic-ir-json', 'MY-STM32', 'kicad-schematic', 'schematic'),
  convertCase('MY-STM32 native schematic', 'MY-STM32/MY-STM32.kicad_sch', 'kicad-schematic', 'MY-STM32', 'kicad-schematic', 'schematic'),
  failureCase('unsupported export exits 1', ['convert', '--input', 'tlp250.kicad_sym', '--format', 'unsupported-format'], 1),
  failureCase('unknown argument exits 2', ['inspect', '--unknown-option'], 2),
  failureCase('missing input exits 3', ['inspect', '--input', '__phase30_missing__.kicad_sym'], 3)
];

const caseResults = existsSync(cppCliPath)
  ? matrixCases.map((testCase) => runMatrixCase(testCase))
  : [{
      name: 'cpp cli exists',
      status: 'fail',
      message: `C++ CLI not found: ${cppCliPath}`,
      expectedExitCode: 0,
      actualExitCode: null
    }];
const report = {
  schemaVersion: '1.0',
  status: caseResults.every((result) => result.status === 'pass') ? 'pass' : 'fail',
  cppCliPath,
  outputDir,
  caseCount: caseResults.length,
  passedCount: caseResults.filter((result) => result.status === 'pass').length,
  cases: caseResults
};

writeFileSync(reportPath, `${JSON.stringify(report, null, 2)}\n`, 'utf8');
console.log(report.status);
console.log(`C++ release matrix report written: ${reportPath}`);
process.exit(report.status === 'pass' ? 0 : 1);

function successCase(name, command, formatId, kind) {
  return {
    name,
    command,
    expectedExitCode: 0,
    expectedOk: true,
    expectedFormatId: formatId,
    expectedKind: kind,
    expectOutputFiles: false
  };
}

function convertCase(name, fixture, format, filename, formatId, kind, extraArgs = []) {
  return {
    name,
    command: [
      'convert',
      '--input',
      fixture,
      ...extraArgs,
      '--format',
      format,
      '--filename',
      filename,
      '--output',
      outputDir
    ],
    expectedExitCode: 0,
    expectedOk: true,
    expectedFormatId: formatId,
    expectedKind: kind,
    expectedOutputFormat: format,
    expectOutputFiles: true
  };
}

function failureCase(name, command, expectedExitCode) {
  return {
    name,
    command,
    expectedExitCode,
    expectedOk: false,
    expectOutputFiles: false
  };
}

function runMatrixCase(testCase) {
  const invocation = spawnSync(cppCliPath, testCase.command, {
    cwd: projectRoot,
    encoding: 'utf8',
    maxBuffer: 64 * 1024 * 1024
  });
  const parsed = parseStdoutJson(invocation.stdout);
  const outputFileChecks = checkOutputFiles(parsed.json?.outputFiles ?? []);
  const failures = [
    invocation.error ? invocation.error.message : null,
    invocation.status !== testCase.expectedExitCode
      ? `process exit ${invocation.status} != expected ${testCase.expectedExitCode}`
      : null,
    !parsed.ok ? parsed.error : null,
    parsed.json?.exitCode !== testCase.expectedExitCode
      ? `json exitCode ${parsed.json?.exitCode} != expected ${testCase.expectedExitCode}`
      : null,
    testCase.expectedOk !== undefined && parsed.json?.ok !== testCase.expectedOk
      ? `json ok ${parsed.json?.ok} != expected ${testCase.expectedOk}`
      : null,
    testCase.expectedFormatId && parsed.json?.formatId !== testCase.expectedFormatId
      ? `formatId ${parsed.json?.formatId} != expected ${testCase.expectedFormatId}`
      : null,
    testCase.expectedKind && parsed.json?.kind !== testCase.expectedKind
      ? `kind ${parsed.json?.kind} != expected ${testCase.expectedKind}`
      : null,
    testCase.expectedOutputFormat && !outputFormats(parsed.json).includes(testCase.expectedOutputFormat)
      ? `missing output/artifact format ${testCase.expectedOutputFormat}`
      : null,
    testCase.expectOutputFiles && outputFileChecks.some((check) => check.status !== 'pass')
      ? 'one or more output files are missing or empty'
      : null
  ].filter(Boolean);

  return {
    name: testCase.name,
    status: failures.length === 0 ? 'pass' : 'fail',
    command: summarizeCommand(testCase.command),
    expectedExitCode: testCase.expectedExitCode,
    actualExitCode: invocation.status,
    jsonExitCode: parsed.json?.exitCode,
    ok: parsed.json?.ok,
    formatId: parsed.json?.formatId,
    kind: parsed.json?.kind,
    artifactFormats: (parsed.json?.artifacts ?? []).map((artifact) => artifact.formatId),
    outputFiles: summarizeOutputFiles(parsed.json?.outputFiles ?? [], outputFileChecks),
    blockingDiagnosticCount: parsed.json?.metrics?.blockingDiagnosticCount ?? 0,
    diagnostics: summarizeDiagnostics(parsed.json?.diagnostics ?? []),
    stderr: invocation.stderr.trim(),
    failures
  };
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
    ...(json?.outputFiles ?? []).map((file) => file.formatId)
  ].filter(Boolean);
}

function checkOutputFiles(outputFiles) {
  return outputFiles.map((file) => {
    const path = typeof file === 'string' ? resolveProjectPath(file) : file.path;
    const exists = typeof path === 'string' && existsSync(path);
    const stats = exists ? statSync(path) : null;
    const sizeBytes = stats?.size ?? 0;
    const nonEmptyDirectory = stats?.isDirectory() ? readdirSync(path).length > 0 : false;
    return {
      path,
      status: exists && (sizeBytes > 0 || nonEmptyDirectory) ? 'pass' : 'fail',
      sizeBytes
    };
  });
}

function summarizeOutputFiles(outputFiles, checks) {
  return outputFiles.map((file, index) => ({
    filename: typeof file === 'string' ? file : file.filename,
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

function parseArgs(rawArgs) {
  const parsed = {
    cppCli: undefined,
    report: undefined
  };

  for (let index = 0; index < rawArgs.length; index += 1) {
    const arg = rawArgs[index];
    switch (arg) {
      case '--':
        break;
      case '--cpp-cli':
        parsed.cppCli = readValue(rawArgs, ++index, arg);
        break;
      case '--report':
        parsed.report = readValue(rawArgs, ++index, arg);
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
