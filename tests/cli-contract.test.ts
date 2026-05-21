import { existsSync, mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, describe, expect, it } from 'vitest';
import { runKicadCli, type KicadCliIo, type KicadCliJsonResult } from '@kicad-interop/cli';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const tlp250Path = resolve(projectRoot, 'tlp250.kicad_sym');
const fourXxxPath = resolve(projectRoot, '4xxx');
const fourXxxKicadPath = resolve(projectRoot, '4xxx.kicad_sym');
const seventyFourPath = resolve(projectRoot, '74xGxx');
const tlp250Source = readFileSync(tlp250Path, 'utf8');
const seventyFourSource = readFileSync(seventyFourPath, 'utf8');

const tempDirs: string[] = [];

afterEach(() => {
  while (tempDirs.length > 0) {
    const dir = tempDirs.pop();
    if (dir) {
      rmSync(dir, { recursive: true, force: true });
    }
  }
});

describe('Node CLI / PC integration contract', () => {
  it('inspect 支持 stdin 并输出 JSON metrics', async () => {
    const harness = createCliHarness(tlp250Source);
    const exitCode = await runKicadCli(['inspect', '--input', '-'], harness.io);
    const result = harness.result();

    expect(exitCode).toBe(0);
    expect(harness.stderr()).toBe('');
    expect(result).toMatchObject({
      schemaVersion: '1.0',
      command: 'inspect',
      ok: true,
      exitCode: 0,
      formatId: 'kicad-symbol-lib',
      kind: 'symbol-library'
    });
    expect(result.metrics?.symbolDefinitionCount).toBe(1);
  });

  it('import 支持 GSch 文件并返回同一 Symbol IR JSON contract', async () => {
    const harness = createCliHarness();
    const exitCode = await runKicadCli([
      'import',
      '--input',
      fourXxxPath,
      '--input-format',
      'gsch-symbol-lib'
    ], harness.io);
    const result = harness.result();

    expect(exitCode).toBe(0);
    expect(result.ok).toBe(true);
    expect(result.formatId).toBe('gsch-symbol-lib');
    expect(result.document?.kind).toBe('symbol-library');
    expect(result.document?.ir.symbols.length).toBeGreaterThan(20);
  });

  it('export 可把 artifact 写入显式文件路径', async () => {
    const outDir = createTempDir();
    const outputPath = join(outDir, 'TLP250.gsch_symbol_lib');
    const harness = createCliHarness();
    const exitCode = await runKicadCli([
      'export',
      '--input',
      tlp250Path,
      '--format',
      'gsch-symbol-lib',
      '--output',
      outputPath
    ], harness.io);
    const result = harness.result();
    const output = readFileSync(outputPath, 'utf8');

    expect(exitCode).toBe(0);
    expect(result.ok).toBe(true);
    expect(result.artifacts?.[0]?.content).toBeUndefined();
    expect(result.outputFiles?.[0]).toMatchObject({
      path: outputPath,
      filename: 'TLP250.gsch_symbol_lib',
      formatId: 'gsch-symbol-lib'
    });
    expect(output).toContain('(gsch_symbol_lib');
  });

  it('convert 支持 stdout JSON 携带 artifact content', async () => {
    const harness = createCliHarness();
    const exitCode = await runKicadCli([
      'convert',
      '--input',
      fourXxxPath,
      '--format',
      'symbol-ir-json',
      '--filename',
      '4xxx',
      '--output',
      '-'
    ], harness.io);
    const result = harness.result();
    const exported = JSON.parse(result.artifacts?.[0]?.content ?? '{}') as { readonly symbols?: readonly unknown[] };

    expect(exitCode).toBe(0);
    expect(result.ok).toBe(true);
    expect(result.artifacts?.[0]).toMatchObject({
      formatId: 'symbol-ir-json',
      filename: '4xxx.json',
      contentType: 'application/json;charset=utf-8'
    });
    expect(exported.symbols?.length).toBeGreaterThan(20);
  });

  it('convert 支持 74xGxx stdin/stdout GSch round-trip 和显式 filename', async () => {
    const harness = createCliHarness(seventyFourSource);
    const exitCode = await runKicadCli([
      'convert',
      '--input',
      '-',
      '--input-format',
      'gsch-symbol-lib',
      '--format',
      'gsch-symbol-lib',
      '--filename',
      '74xGxx',
      '--output',
      '-'
    ], harness.io);
    const result = harness.result();
    const artifact = result.artifacts?.[0];

    expect(exitCode).toBe(0);
    expect(harness.stderr()).toBe('');
    expect(result.ok).toBe(true);
    expect(artifact).toMatchObject({
      formatId: 'gsch-symbol-lib',
      filename: '74xGxx.gsch_symbol_lib',
      contentType: 'application/x-gsch-symbol-library;charset=utf-8'
    });
    expect(artifact?.content).toContain('(gsch_symbol_lib');
    expect(artifact?.content).toContain('74AUC1G74');
  });

  it('convert 支持 74xGxx 文本文件路径导入并导出 GSch 文本文件', async () => {
    const outDir = createTempDir();
    const outputPath = join(outDir, '74xGxx.gsch_symbol_lib');
    const harness = createCliHarness();
    const exitCode = await runKicadCli([
      'convert',
      '--input',
      seventyFourPath,
      '--input-format',
      'gsch-symbol-lib',
      '--format',
      'gsch-symbol-lib',
      '--filename',
      '74xGxx',
      '--output',
      outputPath
    ], harness.io);
    const result = harness.result();
    const output = readFileSync(outputPath, 'utf8');

    expect(exitCode).toBe(0);
    expect(harness.stderr()).toBe('');
    expect(result.ok).toBe(true);
    expect(result.artifacts?.[0]?.content).toBeUndefined();
    expect(result.outputFiles?.[0]).toMatchObject({
      path: outputPath,
      filename: '74xGxx.gsch_symbol_lib',
      formatId: 'gsch-symbol-lib'
    });
    expect(output).toContain('(gsch_symbol_lib');
    expect(output).toContain('74AUC1G74');
  });

  it('Phase 23 convert 覆盖 4xxx.kicad_sym DISA extension-preserved semantic round-trip 输出', async () => {
    const outDir = createTempDir();
    const harness = createCliHarness();
    const exitCode = await runKicadCli([
      'convert',
      '--input',
      fourXxxKicadPath,
      '--input-format',
      'kicad-symbol-lib',
      '--format',
      'disa-json-dsym',
      '--format',
      'disa-xml-dsym',
      '--filename',
      '4xxx',
      '--output',
      outDir
    ], harness.io);
    const result = harness.result();
    const outputFiles = result.outputFiles ?? [];
    const outputFormats = [...new Set(outputFiles.map((file) => file.formatId))].sort();
    const jsonFile = outputFiles.find((file) => file.filename === '4001.json.dsym');
    const xmlFile = outputFiles.find((file) => file.filename === '4001.xml.dsym');

    if (!jsonFile || !xmlFile) {
      throw new Error('Expected Phase 23 DISA round-trip artifacts for 4xxx.kicad_sym');
    }

    const jsonOutput = readFileSync(jsonFile.path, 'utf8');
    const xmlOutput = readFileSync(xmlFile.path, 'utf8');

    expect(exitCode).toBe(0);
    expect(harness.stderr()).toBe('');
    expect(result.ok).toBe(true);
    expect(result.formatId).toBe('kicad-symbol-lib');
    expect(outputFormats).toEqual(['disa-json-dsym', 'disa-xml-dsym']);
    expect(outputFiles).toHaveLength((result.metrics?.symbolDefinitionCount ?? 0) * 2);
    expect(outputFiles.every((file) => file.sizeBytes > 0 && existsSync(file.path))).toBe(true);
    expect(jsonOutput).toContain('"Symbol"');
    expect(xmlOutput).toContain('<Symbol>');
  });

  it('validate 对阻断诊断返回 exit code 1，stdout 仍是 JSON 且 stderr 有摘要', async () => {
    const harness = createCliHarness('(unsupported_root)');
    const exitCode = await runKicadCli(['validate', '--input', '-'], harness.io);
    const result = harness.result();

    expect(exitCode).toBe(1);
    expect(result.ok).toBe(false);
    expect(result.diagnostics[0]).toMatchObject({
      severity: 'blocking',
      code: 'PARSE_ERROR'
    });
    expect(harness.stderr()).toContain('Unsupported KiCad document root');
  });

  it('参数错误和大小限制使用独立退出码', async () => {
    const usageHarness = createCliHarness();
    const usageExit = await runKicadCli(['unknown'], usageHarness.io);
    const usageResult = usageHarness.result();

    const limitHarness = createCliHarness('abcdef');
    const limitExit = await runKicadCli(['inspect', '--input', '-', '--max-bytes', '3'], limitHarness.io);
    const limitResult = limitHarness.result();

    expect(usageExit).toBe(2);
    expect(usageResult.diagnostics[0]?.code).toBe('CLI_USAGE');
    expect(limitExit).toBe(3);
    expect(limitResult.diagnostics[0]?.code).toBe('CLI_IO_ERROR');
    expect(limitHarness.stderr()).toContain('Input exceeds 3 bytes');
  });

  it('package bin 和 PC 集成文档覆盖三类宿主 contract', () => {
    const cliPackageJson = JSON.parse(readFileSync(resolve(projectRoot, 'apps/cli/package.json'), 'utf8')) as {
      readonly bin?: Record<string, string>;
    };
    const docs = readFileSync(resolve(projectRoot, 'docs/pc-integration-contract.md'), 'utf8');

    expect(cliPackageJson.bin?.['kicad-symbol-toolkit']).toBe('./dist/cli.js');
    expect(docs).toContain('Node / Electron');
    expect(docs).toContain('Tauri Sidecar');
    expect(docs).toContain('Qt / C++ Process Call');
    expect(docs).toContain('Exit Codes');
    expect(docs).toContain('--max-bytes');
  });
});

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
  const dir = mkdtempSync(join(tmpdir(), 'kicad-cli-'));
  tempDirs.push(dir);
  return dir;
}
