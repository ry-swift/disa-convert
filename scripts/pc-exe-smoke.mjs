import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, relative, resolve } from 'node:path';
import process from 'node:process';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const exePath = resolve(projectRoot, process.env.KICAD_SYMBOL_TOOLKIT_EXE ?? 'dist-exe/kicad-symbol-toolkit-win-x64.exe');

if (process.platform !== 'win32') {
  throw new Error('Windows exe smoke must run on Windows, because the target artifact is a .exe file.');
}

if (!existsSync(exePath)) {
  throw new Error(`缺少构建后的 Windows exe：${relative(projectRoot, exePath)}。请先运行 npm run build:exe:win。`);
}

const tempDir = mkdtempSync(join(tmpdir(), 'kicad-pc-exe-'));

try {
  await verifyInspect();
  await verifyGschFileExport();
  await verifyDisaJsonSymbolExport();
  await verifyDisaXmlDirectoryExport();
  console.log('PC exe smoke passed.');
} finally {
  rmSync(tempDir, { recursive: true, force: true });
}

async function verifyInspect() {
  const invocation = await runExe(['inspect', '--input', 'tlp250.kicad_sym']);
  const result = parseJsonResult(invocation);

  assert.equal(invocation.exitCode, 0);
  assert.equal(invocation.stderr, '');
  assert.equal(result.ok, true);
  assert.equal(result.exitCode, 0);
  assert.equal(result.command, 'inspect');
  assert.equal(result.formatId, 'kicad-symbol-lib');
  assert.equal(result.kind, 'symbol-library');
}

async function verifyGschFileExport() {
  const outputPath = join(tempDir, '74xGxx.gsch_symbol_lib');
  const invocation = await runExe([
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
  const invocation = await runExe([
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
  const invocation = await runExe([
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

async function runExe(args) {
  const child = spawn(exePath, args, {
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
          rejectPromise(new Error(`exe 调用超时 ${timeoutMs}ms：${formatArgs(args)}`));
          return;
        }
        if (signal) {
          rejectPromise(new Error(`exe 被信号 ${signal} 终止：${formatArgs(args)}`));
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
      `stdout 不是合法 JSON：${relative(projectRoot, exePath)} ${formatArgs(invocation.args)}`,
      `stdout: ${invocation.stdout}`,
      `stderr: ${invocation.stderr}`,
      error instanceof Error ? error.message : String(error)
    ].join('\n'));
  }
}

function formatArgs(args) {
  return args.join(' ');
}
