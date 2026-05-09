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
} from '../src/index.js';
import {
  createGschSymbolExportPayload,
  parseSymbolWorkbenchImportContent
} from '../src/web/export/kicad-symbol-export.js';
import { runKicadCli } from '../src/cli.js';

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
    const commentedDisaJson = parseSymbolWorkbenchImportContent(disaJsonSource, 'video_schlib_VCC.json.dsym');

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

  it('Web registry import helper 保持 DISA JSON 兼容并阻断无效输入', () => {
    const strictJsonSource = JSON.stringify(parseDisaSymbolPackageXml(disaXmlSource).packageJson);
    const jsonPayload = parseSymbolWorkbenchImportContent(strictJsonSource, 'video_schlib_VCC.json.dsym');
    const commentedJsonPayload = parseSymbolWorkbenchImportContent(disaJsonSource, 'video_schlib_VCC.json.dsym');
    const brokenPayload = parseSymbolWorkbenchImportContent('{"SymbolShape":[{"ID":"shape","Shape":"missing"}]}', 'broken.json.dsym');

    expect(jsonPayload.sourceFormat).toBe('disa-json-dsym');
    expect(jsonPayload.library.symbols[0]?.name).toBe('video_schlib_VCC');
    expect(commentedJsonPayload.diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')).toBe(true);
    expect(brokenPayload.diagnostics.some((diagnostic) => diagnostic.severity === 'blocking')).toBe(true);
  });

  it('Phase 21 覆盖无扩展名 Web 文本导入和 GSch 文本导出 filename contract', () => {
    for (const fixture of [
      { source: fourXxxSource, filename: '4xxx', output: '4xxx.gsch_symbol_lib' },
      { source: seventyFourSource, filename: '74xGxx', output: '74xGxx.gsch_symbol_lib' }
    ]) {
      const importPayload = parseSymbolWorkbenchImportContent(fixture.source, fixture.filename);
      const exportPayload = createGschSymbolExportPayload(importPayload.library, { filename: importPayload.filename });

      expect(importPayload.sourceFormat).toBe('gsch-symbol-lib');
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

  it('发布脚本和文档覆盖 release gate、public API、格式和安全边界', () => {
    const packageJson = JSON.parse(readFileSync(resolve(projectRoot, 'package.json'), 'utf8')) as {
      readonly scripts?: Record<string, string>;
    };
    const matrix = readFileSync(resolve(projectRoot, 'docs/release-regression-matrix.md'), 'utf8');
    const notes = readFileSync(resolve(projectRoot, 'docs/release-notes-v2.2.md'), 'utf8');

    expect(packageJson.scripts?.['release:matrix']).toContain('npm run build');
    expect(packageJson.scripts?.['release:matrix']).toContain('node dist/cli.js inspect');
    expect(matrix).toContain('4xxx');
    expect(matrix).toContain('74xGxx');
    expect(matrix).toContain('video_schlib_VCC.json.dsym');
    expect(matrix).toContain('MY-STM32/MY-STM32.kicad_sch');
    expect(notes).toContain('Public API');
    expect(notes).toContain('Supported Formats');
    expect(notes).toContain('Unsupported Or Limited Fields');
    expect(notes).toContain('Node / Electron');
    expect(notes).toContain('Tauri Sidecar');
    expect(notes).toContain('Qt / C++ Process Call');
  });
});
