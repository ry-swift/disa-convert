import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import {
  diffSymbolLibrarySemantics,
  exportKicadSdkArtifacts,
  parseDisaSymbolPackageXml,
  parseGschSymbolLibrary,
  parseKicadSdkDocument,
  toSymbolLibraryIR,
  validateDisaSymbolPackageJson
} from '@kicad-interop/sdk';
import { getParserProvider } from '../apps/api/src/parser-provider.js';
import { runKicadCli } from '@kicad-interop/cli';
import { createDisaSymbolRoundTripReport } from '../scripts/validate-disa-symbol-roundtrip.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const tlp250Source = readFileSync(resolve(projectRoot, 'tlp250.kicad_sym'), 'utf8');
const fourXxxSource = readFileSync(resolve(projectRoot, '4xxx'), 'utf8');
const seventyFourSource = readFileSync(resolve(projectRoot, '74xGxx'), 'utf8');
const disaXmlSource = readFileSync(resolve(projectRoot, 'video_schlib_VCC.xml.dsym'), 'utf8');
const disaJsonSource = readFileSync(resolve(projectRoot, 'video_schlib_VCC.json.dsym'), 'utf8');
const schematicSource = readFileSync(resolve(projectRoot, 'MY-STM32/MY-STM32.kicad_sch'), 'utf8');

describe('v2.2 release regression matrix', () => {
  it('覆盖 KiCad native、GSch、DISA 和 schematic fixtures 的 SDK smoke', () => {
    const tlp250 = parseKicadSdkDocument(tlp250Source, { format: 'kicad-symbol-lib' });
    const fourXxx = parseKicadSdkDocument(fourXxxSource, { format: 'gsch-symbol-lib' });
    const seventyFour = parseKicadSdkDocument(seventyFourSource, { format: 'gsch-symbol-lib' });
    const schematic = parseKicadSdkDocument(schematicSource, { format: 'kicad-schematic' });
    const disaXml = parseDisaSymbolPackageXml(disaXmlSource);
    const commentedDisaJson = getParserProvider().parse({
      source: disaJsonSource,
      fileName: 'video_schlib_VCC.json.dsym'
    });

    expect(tlp250.ok).toBe(true);
    expect(fourXxx.ok).toBe(true);
    expect(seventyFour.ok).toBe(true);
    expect(schematic.ok).toBe(true);
    expect(disaXml.diagnostics.filter((diagnostic) => diagnostic.severity === 'blocking')).toEqual([]);
    expect(() => validateDisaSymbolPackageJson(disaXml.packageJson)).not.toThrow();
    expect(commentedDisaJson.diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')).toBe(true);
  });

  it('发布矩阵中的关键 artifact format 均可由 SDK 导出', () => {
    const parsed = parseKicadSdkDocument(tlp250Source, { format: 'kicad-symbol-lib' });
    if (!parsed.ok) {
      throw new Error('Expected tlp250 fixture to parse');
    }

    const exported = exportKicadSdkArtifacts(parsed.document, {
      formats: ['kicad-symbol-lib', 'gsch-symbol-lib', 'symbol-ir-json', 'disa-json-dsym', 'disa-xml-dsym'],
      filename: 'TLP250'
    });

    expect(exported.ok).toBe(true);
    expect(exported.artifacts.map((artifact) => artifact.formatId)).toEqual([
      'kicad-symbol-lib',
      'gsch-symbol-lib',
      'symbol-ir-json',
      'disa-json-dsym',
      'disa-xml-dsym'
    ]);
    expect(exported.artifacts.every((artifact) => artifact.sizeBytes > 0)).toBe(true);
  });

  it('DISA XML 导入后可导出 KiCad 与 GSch 符号库', () => {
    const parsed = parseKicadSdkDocument(disaXmlSource, { format: 'disa-xml-dsym' });
    if (!parsed.ok) {
      throw new Error('Expected DISA XML fixture to parse');
    }

    const exported = exportKicadSdkArtifacts(parsed.document, {
      formats: ['kicad-symbol-lib', 'gsch-symbol-lib'],
      filename: 'video_schlib_VCC'
    });

    expect(exported.ok).toBe(true);
    expect(exported.artifacts.map((artifact) => artifact.formatId)).toEqual([
      'kicad-symbol-lib',
      'gsch-symbol-lib'
    ]);

    const kicad = parseKicadSdkDocument(exported.artifacts[0]?.content ?? '', { format: 'kicad-symbol-lib' });
    const gsch = parseGschSymbolLibrary(exported.artifacts[1]?.content ?? '');
    expect(kicad.ok).toBe(true);
    expect(gsch.symbols[0]?.name).toBe('video_schlib_VCC');
  });

  it('GSch fixtures export 后可重新解析并保持支持字段语义', () => {
    const sourceLibrary = parseGschSymbolLibrary(seventyFourSource);
    const sourceIR = toSymbolLibraryIR({
      ...sourceLibrary,
      symbols: sourceLibrary.symbols.slice(0, 5)
    });
    const parsed = parseKicadSdkDocument(fourXxxSource, { format: 'gsch-symbol-lib' });
    if (!parsed.ok) {
      throw new Error('Expected 4xxx fixture to parse');
    }
    const exported = exportKicadSdkArtifacts(parsed.document, { formats: ['gsch-symbol-lib'] });
    const reparsedIR = toSymbolLibraryIR(parseGschSymbolLibrary(exported.artifacts[0]?.content ?? ''));

    expect(exported.ok).toBe(true);
    expect(diffSymbolLibrarySemantics(toSymbolLibraryIR(parseGschSymbolLibrary(fourXxxSource)), reparsedIR).changes).toEqual([]);
    expect(sourceIR.symbols.find((symbol) => symbol.name === '74AUC1G74')).toBeDefined();
  });

  it('Phase 23 覆盖 4xxx.kicad_sym DISA extension-preserved semantic parity gate', () => {
    const report = createDisaSymbolRoundTripReport({ input: '4xxx.kicad_sym' });
    const routeIds = report.routes.map((route) => `${route.disaFormat}->${route.targetFormat}`).sort();

    expect(report.source).toBe('4xxx.kicad_sym');
    expect(report.ok).toBe(true);
    expect(routeIds).toEqual([
      'disa-json-dsym->gsch-symbol-lib',
      'disa-json-dsym->kicad-symbol-lib',
      'disa-xml-dsym->gsch-symbol-lib',
      'disa-xml-dsym->kicad-symbol-lib'
    ]);
    expect(report.routes).toHaveLength(4);
    expect(report.routes.every((route) => route.semanticChangeCount === 0)).toBe(true);
    expect(report.routes.flatMap((route) => route.diagnostics).every((diagnostic) => diagnostic.severity !== 'blocking')).toBe(true);
  });

  it('Node API import provider 保持 DISA JSON 兼容并阻断无效输入', () => {
    const strictJsonSource = JSON.stringify(parseDisaSymbolPackageXml(disaXmlSource).packageJson);
    const provider = getParserProvider();
    const jsonPayload = provider.parse({ source: strictJsonSource, fileName: 'video_schlib_VCC.json.dsym' });
    const commentedJsonPayload = provider.parse({ source: disaJsonSource, fileName: 'video_schlib_VCC.json.dsym' });
    const brokenPayload = provider.parse({ source: '{"SymbolShape":[{"ID":"shape","Shape":"missing"}]}', fileName: 'broken.json.dsym' });

    expect(jsonPayload.ok).toBe(true);
    if (!jsonPayload.ok || jsonPayload.document.kind !== 'symbol-library') {
      throw new Error('Expected strict DISA JSON import to succeed');
    }
    expect(jsonPayload.document.ir.symbols[0]?.name).toBe('video_schlib_VCC');
    expect(commentedJsonPayload.diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')).toBe(true);
    expect(brokenPayload.diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')).toBe(true);
  });

  it('Phase 21 覆盖无扩展名 Node API 文本导入和 GSch 文本导出 filename contract', () => {
    const provider = getParserProvider();
    for (const fixture of [
      { source: fourXxxSource, filename: '4xxx', output: '4xxx.gsch_symbol_lib' },
      { source: seventyFourSource, filename: '74xGxx', output: '74xGxx.gsch_symbol_lib' }
    ]) {
      const importPayload = provider.parse({ source: fixture.source, fileName: fixture.filename });
      expect(importPayload.ok).toBe(true);
      if (!importPayload.ok || importPayload.document.kind !== 'symbol-library') {
        throw new Error('Expected GSch import to succeed');
      }
      const exported = provider.serialize({
        kind: 'symbol-library',
        ir: importPayload.document.ir,
        targetFormat: 'gsch-symbol-lib',
        fileName: fixture.filename
      });
      expect(exported.ok).toBe(true);
      if (!exported.ok) {
        throw new Error('Expected GSch export to succeed');
      }
      const exportPayload = {
        filename: exported.artifact.fileName,
        mimeType: exported.artifact.contentType,
        content: exported.artifact.content ?? '',
        sizeBytes: exported.artifact.sizeBytes
      };

      expect(importPayload.diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')).toBe(false);
      expect(exportPayload.filename).toBe(fixture.output);
      expect(exportPayload.mimeType).toBe('application/x-gsch-symbol-library;charset=utf-8');
      expect(exportPayload.content).toContain('(gsch_symbol_lib');
      expect(exportPayload.content.endsWith('\n')).toBe(true);
      expect(exportPayload.sizeBytes).toBeGreaterThan(0);
    }
  });

  it('CLI/PC sidecar security gate enforces max bytes and JSON stdout', async () => {
    let stdout = '';
    let stderr = '';
    const exitCode = await runKicadCli(['inspect', '--input', '-', '--max-bytes', '4'], {
      readStdin: async () => 'abcdef',
      writeStdout: (text) => {
        stdout += text;
      },
      writeStderr: (text) => {
        stderr += text;
      }
    });
    const result = JSON.parse(stdout) as { readonly diagnostics?: readonly { readonly code: string }[] };

    expect(exitCode).toBe(3);
    expect(result.diagnostics?.[0]?.code).toBe('CLI_IO_ERROR');
    expect(stderr).toContain('Input exceeds 4 bytes');
  });

  it('发布脚本和文档覆盖 release gate、workspace API、格式和安全边界', () => {
    const packageJson = JSON.parse(readFileSync(resolve(projectRoot, 'package.json'), 'utf8')) as {
      readonly scripts?: Record<string, string>;
    };
    const matrix = readFileSync(resolve(projectRoot, 'docs/release-regression-matrix.md'), 'utf8');
    const notes = readFileSync(resolve(projectRoot, 'docs/release-notes-v2.2.md'), 'utf8');

    expect(packageJson.scripts?.['pc:sidecar:smoke']).toContain('pnpm run build:packages');
    expect(packageJson.scripts?.['pc:sidecar:smoke']).toContain('pc:sidecar:smoke:dist');
    expect(packageJson.scripts?.['pc:sidecar:smoke:dist']).toContain('scripts/pc-sidecar-smoke.mjs');
    expect(packageJson.scripts?.['release:matrix']).toContain('pnpm run build:packages');
    expect(packageJson.scripts?.['release:matrix']).toContain('pc:sidecar:smoke:dist');
    expect(packageJson.scripts?.['release:matrix']).toContain('pnpm run build:web');
    expect(packageJson.scripts?.['package:pc:dry-run']).toContain('validate-npm-pack-dry-run.mjs apps/cli');
    expect(packageJson.scripts?.['release:matrix']).toContain('node apps/cli/dist/cli.js inspect');
    expect(packageJson.scripts?.['validate:disa-symbol-roundtrip']).toContain('validate-disa-symbol-roundtrip.mjs');
    expect(matrix).toContain('4xxx');
    expect(matrix).toContain('4xxx.kicad_sym');
    expect(matrix).toContain('supported `SymbolLibraryIR` semantic parity');
    expect(matrix).toContain('`KicadSymbolIr` DISA 扩展');
    expect(matrix).toContain('byte/canonical 差异可作为 info');
    expect(matrix).toContain('pnpm run validate:disa-symbol-roundtrip');
    expect(matrix).toContain('74xGxx');
    expect(matrix).toContain('pnpm run pc:sidecar:smoke');
    expect(matrix).toContain('video_schlib_VCC.json.dsym');
    expect(matrix).toContain('MY-STM32/MY-STM32.kicad_sch');
    expect(notes).toContain('Workspace API');
    expect(notes).toContain('Supported Formats');
    expect(notes).toContain('Unsupported Or Limited Fields');
    expect(notes).toContain('Node / Electron');
    expect(notes).toContain('Tauri Sidecar');
    expect(notes).toContain('Qt / C++ Process Call');
  });
});
