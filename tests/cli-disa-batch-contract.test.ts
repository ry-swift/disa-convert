import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, describe, expect, it } from 'vitest';
import { runKicadCli, type KicadCliIo, type KicadCliJsonResult } from '@kicad-interop/cli';
import { diffSymbolLibrarySemantics, parseKicadSdkDocument } from '@kicad-interop/sdk';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const fourXxxKicadPath = resolve(projectRoot, '4xxx.kicad_sym');
const tempDirs: string[] = [];

afterEach(() => {
  while (tempDirs.length > 0) {
    const dir = tempDirs.pop();
    if (dir) {
      rmSync(dir, { recursive: true, force: true });
    }
  }
});

describe('DISA directory batch CLI contract', () => {
  it('JSON DSYM 目录可批量转回 KiCad 并通过 compare-source 语义校验', async () => {
    const { outDir } = await exportDisaDirectory(['disa-json-dsym']);
    const outputPath = join(createTempDir(), '4xxx.rebuilt.kicad_sym');
    const result = await convertDisaDirectory(outDir, 'disa-json-dsym', outputPath);

    expect(result.ok).toBe(true);
    expect(result.formatId).toBe('disa-json-dsym');
    expect(result.outputFiles?.[0]).toMatchObject({
      path: outputPath,
      filename: '4xxx.kicad_sym',
      formatId: 'kicad-symbol-lib'
    });
    expectSemanticParity(readFileSync(outputPath, 'utf8'), '4xxx.rebuilt.kicad_sym');
  });

  it('XML DSYM 目录可批量转回 KiCad 并通过 compare-source 语义校验', async () => {
    const { outDir } = await exportDisaDirectory(['disa-xml-dsym']);
    const outputPath = join(createTempDir(), '4xxx.rebuilt-xml.kicad_sym');
    const result = await convertDisaDirectory(outDir, 'disa-xml-dsym', outputPath);

    expect(result.ok).toBe(true);
    expect(result.formatId).toBe('disa-xml-dsym');
    expect(existsSync(outputPath)).toBe(true);
    expectSemanticParity(readFileSync(outputPath, 'utf8'), '4xxx.rebuilt-xml.kicad_sym');
  });

  it('compare-source 发现 DSYM 语义差异时阻断输出', async () => {
    const { outDir } = await exportDisaDirectory(['disa-json-dsym']);
    const outputPath = join(createTempDir(), 'blocked.kicad_sym');
    tamperDisaJsonSymbolName(join(outDir, '4001.json.dsym'));

    const harness = createCliHarness();
    const exitCode = await runKicadCli(batchConvertArgs(outDir, 'disa-json-dsym', outputPath), harness.io);
    const result = harness.result();
    const blocking = result.diagnostics.find((diagnostic) => diagnostic.code === 'SEMANTIC_DIFF');

    expect(exitCode).toBe(1);
    expect(result.ok).toBe(false);
    expect(blocking).toMatchObject({ severity: 'blocking', code: 'SEMANTIC_DIFF' });
    expect(blocking?.path).toBeTruthy();
    expect(blocking?.details?.changeCount).toBeGreaterThan(0);
    expect(existsSync(outputPath)).toBe(false);
  });

  it('JSON/XML 混合目录在 auto 下失败，显式格式只读取对应 DSYM 类型', async () => {
    const { outDir } = await exportDisaDirectory(['disa-json-dsym', 'disa-xml-dsym']);
    const autoHarness = createCliHarness();
    const autoExitCode = await runKicadCli([
      'convert',
      '--input',
      outDir,
      '--input-format',
      'auto',
      '--format',
      'kicad-symbol-lib',
      '--output',
      join(createTempDir(), 'auto.kicad_sym')
    ], autoHarness.io);
    const autoResult = autoHarness.result();

    const explicitOutputPath = join(createTempDir(), 'explicit.kicad_sym');
    const explicitResult = await convertDisaDirectory(outDir, 'disa-json-dsym', explicitOutputPath);

    expect(autoExitCode).toBe(2);
    expect(autoResult.ok).toBe(false);
    expect(autoResult.diagnostics[0]?.code).toBe('CLI_USAGE');
    expect(autoHarness.stderr()).toContain('contains both .json.dsym and .xml.dsym');
    expect(explicitResult.ok).toBe(true);
    expect(explicitResult.formatId).toBe('disa-json-dsym');
    expect(existsSync(explicitOutputPath)).toBe(true);
  });
});

async function exportDisaDirectory(formats: readonly ('disa-json-dsym' | 'disa-xml-dsym')[]): Promise<{
  readonly outDir: string;
  readonly result: KicadCliJsonResult;
}> {
  const outDir = createTempDir();
  const harness = createCliHarness();
  const exitCode = await runKicadCli([
    'convert',
    '--input',
    fourXxxKicadPath,
    '--input-format',
    'kicad-symbol-lib',
    ...formats.flatMap((format) => ['--format', format]),
    '--filename',
    '4xxx',
    '--output',
    outDir
  ], harness.io);
  const result = harness.result();

  expect(exitCode).toBe(0);
  expect(harness.stderr()).toBe('');
  expect(result.ok).toBe(true);
  expect(result.outputFiles?.length).toBe((result.metrics?.symbolDefinitionCount ?? 0) * formats.length);
  return { outDir, result };
}

async function convertDisaDirectory(
  outDir: string,
  format: 'disa-json-dsym' | 'disa-xml-dsym',
  outputPath: string
): Promise<KicadCliJsonResult> {
  const harness = createCliHarness();
  const exitCode = await runKicadCli(batchConvertArgs(outDir, format, outputPath), harness.io);

  expect(exitCode).toBe(0);
  expect(harness.stderr()).toBe('');
  return harness.result();
}

function batchConvertArgs(
  outDir: string,
  format: 'disa-json-dsym' | 'disa-xml-dsym',
  outputPath: string
): string[] {
  return [
    'convert',
    '--input',
    outDir,
    '--input-format',
    format,
    '--format',
    'kicad-symbol-lib',
    '--filename',
    '4xxx',
    '--compare-source',
    fourXxxKicadPath,
    '--output',
    outputPath
  ];
}

function expectSemanticParity(content: string, fileName: string): void {
  const diff = diffSymbolLibrarySemantics(
    parseKicadSymbolIr(readFileSync(fourXxxKicadPath, 'utf8'), '4xxx.kicad_sym'),
    parseKicadSymbolIr(content, fileName)
  );
  expect(diff.changes).toEqual([]);
}

function parseKicadSymbolIr(content: string, fileName: string) {
  const parsed = parseKicadSdkDocument(content, { format: 'kicad-symbol-lib', fileName });
  expect(parsed.ok).toBe(true);
  if (!parsed.ok || parsed.document.kind !== 'symbol-library') {
    throw new Error(`Expected ${fileName} to parse as KiCad symbol library`);
  }
  return parsed.document.ir;
}

function tamperDisaJsonSymbolName(path: string): void {
  const packageJson = JSON.parse(readFileSync(path, 'utf8')) as {
    readonly Symbol?: Array<{ KicadSymbolIr?: string }>;
  };
  const symbol = packageJson.Symbol?.[0];
  if (!symbol?.KicadSymbolIr) {
    throw new Error(`Expected ${path} to contain KicadSymbolIr extension`);
  }
  const symbolIr = JSON.parse(decodeURIComponent(symbol.KicadSymbolIr)) as { readonly name: string };
  symbol.KicadSymbolIr = encodeURIComponent(JSON.stringify({
    ...symbolIr,
    name: `${symbolIr.name}_tampered`
  }));
  writeFileSync(path, `${JSON.stringify(packageJson, null, 2)}\n`, 'utf8');
}

function createCliHarness(stdin = ''): {
  readonly io: KicadCliIo;
  readonly stdout: () => string;
  readonly stderr: () => string;
  readonly result: () => KicadCliJsonResult;
} {
  let stdout = '';
  let stderr = '';
  return {
    io: {
      cwd: projectRoot,
      readStdin: async () => stdin,
      writeStdout: (text) => {
        stdout += text;
      },
      writeStderr: (text) => {
        stderr += text;
      }
    },
    stdout: () => stdout,
    stderr: () => stderr,
    result: () => JSON.parse(stdout) as KicadCliJsonResult
  };
}

function createTempDir(): string {
  const dir = mkdtempSync(join(tmpdir(), 'kicad-cli-disa-batch-'));
  tempDirs.push(dir);
  return dir;
}
