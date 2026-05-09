import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { renderSymbolLibraryToSvg } from '../src/web/render/svg-symbol-renderer.js';
import {
  parseSymbolWorkbenchImportContent,
  parseDisaSymbolImportContent,
  createDisaSymbolXmlExportPayloads,
  createDisaSymbolJsonExportPayloads
} from '../src/web/export/kicad-symbol-export.js';
import { SYMBOL_EXPORT_FORMATS, SYMBOL_IMPORT_ACCEPT } from '../src/web/workbench/symbol-format-registry.js';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const vccXmlSource = readFileSync(resolve(projectRoot, 'video_schlib_VCC.xml.dsym'), 'utf8');
const tlp250Source = readFileSync(resolve(projectRoot, 'tlp250.kicad_sym'), 'utf8');
const fourXxxSource = readFileSync(resolve(projectRoot, '4xxx'), 'utf8');
const seventyFourSource = readFileSync(resolve(projectRoot, '74xGxx'), 'utf8');

describe('Web DISA 导入导出集成契约', () => {
  it('统一导入 helper 自动识别 KiCad native 符号库', () => {
    const payload = parseSymbolWorkbenchImportContent(tlp250Source, 'TLP250.kicad_sym');
    const svg = renderSymbolLibraryToSvg(payload.library);

    expect(blockingCodes(payload.diagnostics)).toEqual([]);
    expect(payload.filename).toBe('TLP250');
    expect(payload.sourceFormat).toBe('kicad-symbol-lib');
    expect(payload.symbolCount).toBe(1);
    expect(payload.library.symbols[0]?.name).toBe('TLP250');
    expect(svg).toContain('TLP250');
  });

  it('统一导入 helper 自动识别 GSch 符号库并进入同一 IR 链路', () => {
    const payload = parseSymbolWorkbenchImportContent(fourXxxSource, '4xxx.gsch_symbol_lib');
    const svg = renderSymbolLibraryToSvg({
      ...payload.library,
      symbols: payload.library.symbols.slice(0, 1)
    });

    expect(blockingCodes(payload.diagnostics)).toEqual([]);
    expect(payload.filename).toBe('4xxx');
    expect(payload.sourceFormat).toBe('gsch-symbol-lib');
    expect(payload.symbolCount).toBeGreaterThan(20);
    expect(payload.library.symbols.find((symbol) => symbol.name === '4001')).toBeDefined();
    expect(svg).toContain('<svg');
  });

  it('统一导入 helper 支持无扩展名 4xxx GSch 文本库', () => {
    const payload = parseSymbolWorkbenchImportContent(fourXxxSource, '4xxx');

    expect(blockingCodes(payload.diagnostics)).toEqual([]);
    expect(payload.filename).toBe('4xxx');
    expect(payload.sourceFormat).toBe('gsch-symbol-lib');
    expect(payload.library.symbols.find((symbol) => symbol.name === '4001')).toBeDefined();
  });

  it('统一导入 helper 支持无扩展名 74xGxx GSch 文本库', () => {
    const payload = parseSymbolWorkbenchImportContent(seventyFourSource, '74xGxx');

    expect(blockingCodes(payload.diagnostics)).toEqual([]);
    expect(payload.filename).toBe('74xGxx');
    expect(payload.sourceFormat).toBe('gsch-symbol-lib');
    expect(payload.library.symbols.find((symbol) => symbol.name === '74AUC1G74')).toBeDefined();
  });

  it('统一导入 helper 保留 DISA XML/JSON DSYM 兼容路径', () => {
    const xmlPayload = parseSymbolWorkbenchImportContent(vccXmlSource, 'video_schlib_VCC.xml.dsym');
    const disaJsonPayload = parseSymbolWorkbenchImportContent(
      JSON.stringify(parseDisaSymbolImportContent(vccXmlSource).packageJson),
      'video_schlib_VCC.json.dsym'
    );

    expect(blockingCodes(xmlPayload.diagnostics)).toEqual([]);
    expect(xmlPayload.sourceFormat).toBe('disa-xml-dsym');
    expect(xmlPayload.library.symbols[0]?.name).toBe('video_schlib_VCC');
    expect(blockingCodes(disaJsonPayload.diagnostics)).toEqual([]);
    expect(disaJsonPayload.sourceFormat).toBe('disa-json-dsym');
  });

  it('XML 导入 helper 返回可渲染 SymbolLibraryIR', () => {
    const payload = parseDisaSymbolImportContent(vccXmlSource, 'video_schlib_VCC.xml.dsym');
    const svg = renderSymbolLibraryToSvg(payload.library);

    expect(blockingCodes(payload.diagnostics)).toEqual([]);
    expect(payload.filename).toBe('video_schlib_VCC');
    expect(payload.symbolCount).toBe(1);
    expect(payload.library.symbols[0]?.name).toBe('video_schlib_VCC');
    expect(svg).toContain('VCC');
  });

  it('JSON 导入 helper 接受 strict JSON DSYM 内容', () => {
    const xmlPayload = parseDisaSymbolImportContent(vccXmlSource, 'video_schlib_VCC.xml.dsym');
    const jsonPayload = parseDisaSymbolImportContent(JSON.stringify(xmlPayload.packageJson), 'video_schlib_VCC.json.dsym');

    expect(blockingCodes(jsonPayload.diagnostics)).toEqual([]);
    expect(jsonPayload.filename).toBe('video_schlib_VCC');
    expect(jsonPayload.library.symbols[0]?.units[0]?.pins[0]?.name).toBe('VCC');
  });

  it('阻断诊断会进入导入结果，供 App 保持当前工作台状态', () => {
    const payload = parseDisaSymbolImportContent('{"SymbolShape":[{"ID":"shape","Shape":"missing"}]}', 'broken.json.dsym');

    expect(blockingCodes(payload.diagnostics)).toContain('DANGLING_REF');
    expect(payload.symbolCount).toBe(0);
  });

  it('XML 和 JSON 导出 payload 都可从导入后的 IR 生成', () => {
    const payload = parseDisaSymbolImportContent(vccXmlSource, 'video_schlib_VCC.xml.dsym');
    const xmlPayloads = createDisaSymbolXmlExportPayloads(payload.library);
    const jsonPayloads = createDisaSymbolJsonExportPayloads(payload.library);

    expect(xmlPayloads[0]?.filename).toBe('video_schlib_VCC.xml.dsym');
    expect(xmlPayloads[0]?.content).toContain('<root xmlns=');
    expect(jsonPayloads[0]?.filename).toBe('video_schlib_VCC.json.dsym');
    expect(JSON.parse(jsonPayloads[0]?.content ?? '{}').Symbol?.[0]?.Name).toBe('video_schlib_VCC');
  });

  it('App 源码暴露 DISA 导入和 XML+JSON 打包导出挂钩', () => {
    const source = readFileSync(resolve(projectRoot, 'src/web/App.vue'), 'utf8');
    const mainSource = readFileSync(resolve(projectRoot, 'src/web/main.ts'), 'utf8');
    const exportDispatchSource = readFileSync(resolve(projectRoot, 'src/web/workbench/export-dispatch.ts'), 'utf8');

    expect(source).toContain('parseSymbolWorkbenchImportContent');
    expect(source).toContain('symbolSourceBaseName');
    expect(source).toContain('importSymbolTextContent');
    expect(source).toContain('submitTextImport');
    expect(source).toContain('createGschSymbolExportPayload');
    expect(source).toContain('openGschExportPreview');
    expect(source).toContain('copyGschExportText');
    expect(source).toContain('downloadGschExportPreview');
    expect(source).toContain('navigator.clipboard.writeText');
    expect(source).toContain('GSch 文本已复制');
    expect(source).toContain('复制失败：浏览器拒绝访问剪贴板，请在文本框中手动复制。');
    expect(source).toContain('预览 GSch 文本');
    expect(source).toContain('GSch 文本导出预览');
    expect(source).toContain('GSch 符号库导出文本');
    expect(source).toContain('下载 GSch');
    expect(source).toContain('<textarea');
    expect(source).toContain('readonly');
    expect(source).not.toContain('v-html="gschExportPreview');
    expect(source).toContain('导入文本');
    expect(source).toContain('粘贴 GSch 符号库文本');
    expect(source).toContain('请输入 GSch 符号库文本后再导入。');
    expect(source).toContain('当前符号库未被替换');
    expect(mainSource).toContain('Modal');
    expect(source).toContain('exportDisaBundle');
    expect(source).toContain('exportGschLibrary');
    expect(source).toContain('symbol-disa');
    expect(source).toContain('symbol-gsch');
    expect(exportDispatchSource).toContain('getSymbolExportFormat');
    expect(SYMBOL_EXPORT_FORMATS.find((format) => format.target === 'symbol-disa')?.buttonLabel).toBe('导出 XML+JSON');
    expect(SYMBOL_EXPORT_FORMATS.find((format) => format.target === 'symbol-gsch')?.artifactFormat).toBe('gsch-symbol-lib');
    expect(SYMBOL_IMPORT_ACCEPT).toContain('.kicad_sym');
    expect(SYMBOL_IMPORT_ACCEPT).toContain('.gsch_symbol_lib');
    expect(SYMBOL_IMPORT_ACCEPT).toContain('.xml.dsym');
    expect(SYMBOL_IMPORT_ACCEPT).toContain('.json.dsym');
    expect(SYMBOL_IMPORT_ACCEPT).toContain('text/plain');
    expect(source).toContain('blocking');
  });
});

function blockingCodes(diagnostics: readonly { readonly severity: string; readonly code: string }[]): readonly string[] {
  return diagnostics.filter((diagnostic) => diagnostic.severity === 'blocking').map((diagnostic) => diagnostic.code);
}
