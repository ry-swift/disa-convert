import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const cliPath = resolve(projectRoot, 'apps/cli/dist/cli.js');

if (!existsSync(cliPath)) {
  throw new Error('缺少构建后的 CLI：apps/cli/dist/cli.js。请先运行 npm run build:packages。');
}

const tempDir = mkdtempSync(join(tmpdir(), 'kicad-pc-sidecar-'));

try {
  await verifyGschFileExport();
  await verifyDisaJsonSymbolExport();
  await verifyDisaXmlDirectoryExport();
  await verifyPhase23DisaRoundTripArtifacts();
  await verifyDisaDirectoryRebuildWithCompareSource();
  await verifyStdoutArtifactExport();
  await verifyErrorExitCodes();
  console.log('PC sidecar smoke passed.');
} finally {
  rmSync(tempDir, { recursive: true, force: true });
}

async function verifyGschFileExport() {
  const outputPath = join(tempDir, '74xGxx.gsch_symbol_lib');
  const invocation = await runCli([
    'convert',
    '--input',
    '74xGxx',
    '--input-format',
    'gsch-symbol-lib',
    '--format',
    'gsch-symbol-lib',
    '--filename',
    '74xGxx',
    '--output',
    outputPath
  ]);
  const result = parseJsonResult(invocation);
  const output = readFileSync(outputPath, 'utf8');

  assert.equal(invocation.exitCode, 0);
  assert.equal(invocation.stderr, '');
  assert.equal(result.ok, true);
  assert.equal(result.exitCode, 0);
  assert.equal(result.command, 'convert');
  assert.equal(result.formatId, 'gsch-symbol-lib');
  assert.equal(result.artifacts?.[0]?.content, undefined);
  assert.equal(result.outputFiles?.[0]?.path, outputPath);
  assert.equal(result.outputFiles?.[0]?.filename, '74xGxx.gsch_symbol_lib');
  assert.equal(result.outputFiles?.[0]?.formatId, 'gsch-symbol-lib');
  assert.ok((result.outputFiles?.[0]?.sizeBytes ?? 0) > 0);
  assert.match(output, /\(gsch_symbol_lib/u);
  assert.match(output, /74AUC1G74/u);
}

async function verifyDisaJsonSymbolExport() {
  const outputPath = join(tempDir, 'video_schlib_VCC.kicad_sym');
  const invocation = await runCli([
    'convert',
    '--input',
    'video_schlib_VCC.json.dsym',
    '--format',
    'kicad-symbol-lib',
    '--filename',
    'video_schlib_VCC',
    '--output',
    outputPath
  ]);
  const result = parseJsonResult(invocation);
  const output = readFileSync(outputPath, 'utf8');

  assert.equal(invocation.exitCode, 0);
  assert.equal(invocation.stderr, '');
  assert.equal(result.ok, true);
  assert.equal(result.exitCode, 0);
  assert.equal(result.command, 'convert');
  assert.equal(result.formatId, 'disa-json-dsym');
  assert.equal(result.outputFiles?.[0]?.path, outputPath);
  assert.equal(result.outputFiles?.[0]?.filename, 'video_schlib_VCC.kicad_sym');
  assert.equal(result.outputFiles?.[0]?.formatId, 'kicad-symbol-lib');
  assert.match(output, /\(kicad_symbol_lib/u);
  assert.match(output, /\(symbol\s+"video_schlib_VCC"/u);
}

async function verifyDisaXmlDirectoryExport() {
  const outputDirectory = join(tempDir, 'directory-output');
  mkdirSync(outputDirectory, { recursive: true });
  const outputPath = join(outputDirectory, 'video_schlib_VCC.kicad_sym');
  const invocation = await runCli([
    'convert',
    '--input',
    'video_schlib_VCC.xml.dsym',
    '--input-format',
    'disa-xml-dsym',
    '--format',
    'kicad-symbol-lib',
    '--filename',
    'video_schlib_VCC',
    '--output',
    outputDirectory
  ]);
  const result = parseJsonResult(invocation);
  const output = readFileSync(outputPath, 'utf8');

  assert.equal(invocation.exitCode, 0);
  assert.equal(invocation.stderr, '');
  assert.equal(result.ok, true);
  assert.equal(result.exitCode, 0);
  assert.equal(result.command, 'convert');
  assert.equal(result.formatId, 'disa-xml-dsym');
  assert.equal(result.outputFiles?.[0]?.path, outputPath);
  assert.equal(result.outputFiles?.[0]?.filename, 'video_schlib_VCC.kicad_sym');
  assert.equal(result.outputFiles?.[0]?.formatId, 'kicad-symbol-lib');
  assert.match(output, /\(kicad_symbol_lib/u);
  assert.match(output, /\(symbol\s+"video_schlib_VCC"/u);
}

async function verifyPhase23DisaRoundTripArtifacts() {
  const outputDirectory = join(tempDir, 'phase-23-disa');
  mkdirSync(outputDirectory, { recursive: true });
  const invocation = await runCli([
    'convert',
    '--input',
    '4xxx.kicad_sym',
    '--input-format',
    'kicad-symbol-lib',
    '--format',
    'disa-json-dsym',
    '--format',
    'disa-xml-dsym',
    '--filename',
    '4xxx',
    '--output',
    outputDirectory
  ]);
  const result = parseJsonResult(invocation);
  const outputFiles = result.outputFiles ?? [];
  const outputFormats = [...new Set(outputFiles.map((file) => file.formatId))].sort();
  const jsonFile = outputFiles.find((file) => file.filename === '4001.json.dsym');
  const xmlFile = outputFiles.find((file) => file.filename === '4001.xml.dsym');

  assert.equal(invocation.exitCode, 0);
  assert.equal(invocation.stderr, '');
  assert.equal(result.ok, true);
  assert.equal(result.exitCode, 0);
  assert.equal(result.command, 'convert');
  assert.equal(result.formatId, 'kicad-symbol-lib');
  assert.deepEqual(outputFormats, ['disa-json-dsym', 'disa-xml-dsym']);
  assert.equal(outputFiles.length, (result.metrics?.symbolDefinitionCount ?? 0) * 2);
  assert.ok(outputFiles.every((file) => file.sizeBytes > 0 && existsSync(file.path)));
  assert.ok(jsonFile, 'Phase 23 round-trip smoke should emit DISA JSON for 4xxx.kicad_sym');
  assert.ok(xmlFile, 'Phase 23 round-trip smoke should emit DISA XML for 4xxx.kicad_sym');
  assert.match(readFileSync(jsonFile.path, 'utf8'), /"Symbol"/u);
  assert.match(readFileSync(xmlFile.path, 'utf8'), /<Symbol>/u);
}

async function verifyDisaDirectoryRebuildWithCompareSource() {
  const disaDirectory = join(tempDir, 'disa-json-batch');
  mkdirSync(disaDirectory, { recursive: true });
  const exportInvocation = await runCli([
    'convert',
    '--input',
    '4xxx.kicad_sym',
    '--input-format',
    'kicad-symbol-lib',
    '--format',
    'disa-json-dsym',
    '--filename',
    '4xxx',
    '--output',
    disaDirectory
  ]);
  const exportResult = parseJsonResult(exportInvocation);
  assert.equal(exportInvocation.exitCode, 0);
  assert.equal(exportInvocation.stderr, '');
  assert.equal(exportResult.ok, true);
  assert.ok((exportResult.outputFiles?.length ?? 0) > 20);

  const outputPath = join(tempDir, '4xxx.rebuilt.kicad_sym');
  const rebuildInvocation = await runCli([
    'convert',
    '--input',
    disaDirectory,
    '--input-format',
    'disa-json-dsym',
    '--format',
    'kicad-symbol-lib',
    '--filename',
    '4xxx',
    '--compare-source',
    '4xxx.kicad_sym',
    '--output',
    outputPath
  ]);
  const rebuildResult = parseJsonResult(rebuildInvocation);
  const output = readFileSync(outputPath, 'utf8');

  assert.equal(rebuildInvocation.exitCode, 0);
  assert.equal(rebuildInvocation.stderr, '');
  assert.equal(rebuildResult.ok, true);
  assert.equal(rebuildResult.exitCode, 0);
  assert.equal(rebuildResult.formatId, 'disa-json-dsym');
  assert.equal(rebuildResult.outputFiles?.[0]?.path, outputPath);
  assert.equal(rebuildResult.outputFiles?.[0]?.filename, '4xxx.kicad_sym');
  assert.equal(rebuildResult.outputFiles?.[0]?.formatId, 'kicad-symbol-lib');
  assert.match(output, /\(kicad_symbol_lib/u);
  assert.match(output, /\(symbol\s+"4001"/u);
}

async function verifyStdoutArtifactExport() {
  const invocation = await runCli([
    'convert',
    '--input',
    '4xxx',
    '--input-format',
    'gsch-symbol-lib',
    '--format',
    'symbol-ir-json',
    '--output',
    '-'
  ]);
  const result = parseJsonResult(invocation);
  const artifact = result.artifacts?.[0];
  const exported = JSON.parse(artifact?.content ?? '{}');

  assert.equal(invocation.exitCode, 0);
  assert.equal(invocation.stderr, '');
  assert.equal(result.ok, true);
  assert.equal(result.exitCode, 0);
  assert.equal(result.command, 'convert');
  assert.equal(result.formatId, 'gsch-symbol-lib');
  assert.equal(artifact?.formatId, 'symbol-ir-json');
  assert.equal(artifact?.contentType, 'application/json;charset=utf-8');
  assert.equal(result.outputFiles, undefined);
  assert.ok(Array.isArray(exported.symbols));
  assert.ok(exported.symbols.length > 20);
}

async function verifyErrorExitCodes() {
  const badInputPath = join(tempDir, 'bad.kicad_sym');
  writeFileSync(badInputPath, '(unsupported_root)\n', 'utf8');

  const blockingInvocation = await runCli(['validate', '--input', badInputPath]);
  const blockingResult = parseJsonResult(blockingInvocation);
  assert.equal(blockingInvocation.exitCode, 1);
  assert.equal(blockingResult.ok, false);
  assert.equal(blockingResult.exitCode, 1);
  assert.equal(blockingResult.diagnostics?.[0]?.severity, 'blocking');
  assert.equal(blockingResult.diagnostics?.[0]?.code, 'PARSE_ERROR');
  assert.match(blockingInvocation.stderr, /Unsupported KiCad document root/u);

  const usageInvocation = await runCli(['unknown']);
  const usageResult = parseJsonResult(usageInvocation);
  assert.equal(usageInvocation.exitCode, 2);
  assert.equal(usageResult.ok, false);
  assert.equal(usageResult.exitCode, 2);
  assert.equal(usageResult.diagnostics?.[0]?.code, 'CLI_USAGE');
  assert.match(usageInvocation.stderr, /Unsupported command/u);

  const ioInvocation = await runCli(['validate', '--input', badInputPath, '--max-bytes', '3']);
  const ioResult = parseJsonResult(ioInvocation);
  assert.equal(ioInvocation.exitCode, 3);
  assert.equal(ioResult.ok, false);
  assert.equal(ioResult.exitCode, 3);
  assert.equal(ioResult.diagnostics?.[0]?.code, 'CLI_IO_ERROR');
  assert.match(ioInvocation.stderr, /Input exceeds 3 bytes/u);
}

async function runCli(args) {
  // PC 宿主必须通过进程 API 参数数组调用 sidecar，不能拼接 shell 字符串。
  const child = spawn(process.execPath, [cliPath, ...args], {
    cwd: projectRoot,
    stdio: ['ignore', 'pipe', 'pipe'],
    windowsHide: true
  });
  const stdoutChunks = [];
  const stderrChunks = [];
  let timedOut = false;
  const timeoutMs = 15000;
  const timer = setTimeout(() => {
    timedOut = true;
    child.kill('SIGKILL');
  }, timeoutMs);

  child.stdout.on('data', (chunk) => {
    stdoutChunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
  });
  child.stderr.on('data', (chunk) => {
    stderrChunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
  });

  try {
    const exitCode = await new Promise((resolvePromise, rejectPromise) => {
      child.once('error', rejectPromise);
      child.once('close', (code, signal) => {
        if (timedOut) {
          rejectPromise(new Error(`CLI 调用超时 ${timeoutMs}ms：${formatArgs(args)}`));
          return;
        }
        if (signal) {
          rejectPromise(new Error(`CLI 被信号 ${signal} 终止：${formatArgs(args)}`));
          return;
        }
        resolvePromise(code ?? 0);
      });
    });
    return {
      args,
      exitCode,
      stdout: Buffer.concat(stdoutChunks).toString('utf8'),
      stderr: Buffer.concat(stderrChunks).toString('utf8')
    };
  } finally {
    clearTimeout(timer);
  }
}

function parseJsonResult(invocation) {
  try {
    const parsed = JSON.parse(invocation.stdout);
    assert.equal(typeof parsed, 'object');
    assert.notEqual(parsed, null);
    return parsed;
  } catch (error) {
    throw new Error([
      `stdout 不是合法 JSON：node ${relative(projectRoot, cliPath)} ${formatArgs(invocation.args)}`,
      `stdout: ${invocation.stdout}`,
      `stderr: ${invocation.stderr}`,
      error instanceof Error ? error.message : String(error)
    ].join('\n'));
  }
}

function formatArgs(args) {
  return args.join(' ');
}
