import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import {
  materializeKicadSymbolLibraryFromIR,
  parseGschSymbolLibrary,
  parseDisaSymbolPackageXml,
  parseKicadSymbolLibrary,
  toSymbolLibraryIRFromDisa,
  toSymbolLibraryIR,
  translateSymbolElementIR,
  updateSymbolElementIR,
  validateDisaSymbolPackageJson,
  type KicadSymbolAst
} from '../src/index.js';
import {
  createDisaSymbolJsonExportFilename,
  createDisaSymbolJsonExportPayloads,
  createDisaSymbolXmlExportFilename,
  createDisaSymbolXmlExportPayloads,
  createGschSymbolExportPayload,
  createKicadSymbolExportFilename,
  createKicadSymbolExportPayload,
  createKicadSymbolJsonExportFilename,
  createKicadSymbolJsonExportPayload,
  parseSymbolWorkbenchImportContent,
  sanitizeKicadSymbolExportBaseName
} from '../src/web/export/kicad-symbol-export.js';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const tlp250Source = readFileSync(resolve(projectRoot, 'tlp250.kicad_sym'), 'utf8');
const fourXxxSource = readFileSync(resolve(projectRoot, '4xxx'), 'utf8');
const seventyFourSource = readFileSync(resolve(projectRoot, '74xGxx'), 'utf8');

describe('浏览器端 KiCad symbol 导出', () => {
  it('生成可重新解析的 .kicad_sym 下载内容', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const payload = createKicadSymbolExportPayload(library);
    const reparsed = parseKicadSymbolLibrary(payload.content);

    expect(payload.filename).toBe('TLP250.kicad_sym');
    expect(payload.mimeType).toContain('kicad-symbol-library');
    expect(payload.content.endsWith('\n')).toBe(true);
    expect(payload.content).toBe(tlp250Source);
    expect(lineCount(payload.content)).toBe(lineCount(tlp250Source));
    expect(payload.sizeBytes).toBe(new TextEncoder().encode(payload.content).byteLength);
    expect(reparsed.symbols[0]?.name).toBe('TLP250');
    expect(reparsed.symbols[0]?.units).toHaveLength(library.symbols[0]?.units.length ?? 0);
  });

  it('编辑后的导出内容可重新解析并保留拖拽后的 pin 坐标', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const editedIR = translateSymbolElementIR(
      toSymbolLibraryIR(library),
      { kind: 'pin', id: 'symbol:TLP250/unit:TLP250_1_1/pin:8:VCC' },
      { x: 0.75, y: -1.25 }
    );
    const payload = createKicadSymbolExportPayload(materializeKicadSymbolLibraryFromIR(library, editedIR));
    const reparsed = parseKicadSymbolLibrary(payload.content);
    const vcc = reparsed.symbols[0]?.units.flatMap((unit) => unit.pins).find((pin) => pin.number === '8' && pin.name === 'VCC');

    expect(payload.content).not.toBe(tlp250Source);
    expect(vcc?.at).toMatchObject({ x: 10.91, y: 6.37, rotation: 180 });
    expect(reparsed.symbols[0]?.properties.length).toBeGreaterThanOrEqual(library.symbols[0]?.properties.length ?? 0);
    expect(reparsed.symbols[0]?.units.length).toBeGreaterThanOrEqual(library.symbols[0]?.units.length ?? 0);
    expect(totalPinCount(reparsed.symbols[0])).toBeGreaterThanOrEqual(totalPinCount(library.symbols[0]));
  });

  it('清理导出文件名中的路径和非法字符', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);

    expect(createKicadSymbolExportFilename(library, '../../Bad Symbol?.kicad_sym')).toBe('Bad_Symbol.kicad_sym');
    expect(sanitizeKicadSymbolExportBaseName('  <>:"|?*  ')).toBe('symbol-library');
  });

  it('生成稳定可解析的当前 IR JSON 下载内容', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const payload = createKicadSymbolJsonExportPayload(toSymbolLibraryIR(library));
    const json = JSON.parse(payload.content);

    expect(payload.filename).toBe('TLP250.json');
    expect(payload.mimeType).toBe('application/json;charset=utf-8');
    expect(payload.content.endsWith('\n')).toBe(true);
    expect(payload.sizeBytes).toBe(new TextEncoder().encode(payload.content).byteLength);
    expect(json).toMatchObject({
      version: 20251024,
      generator: 'kicad_symbol_editor',
      generatorVersion: '10.0',
      symbols: [{ id: 'symbol:TLP250', name: 'TLP250' }]
    });
  });

  it('IR JSON 不暴露 CST 源码位置和未知节点引用', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const payload = createKicadSymbolJsonExportPayload(toSymbolLibraryIR(library));
    const json = JSON.parse(payload.content);

    expect(findForbiddenKeys(json, new Set(['source', 'sourceText', 'span', 'unknownEntries']))).toEqual([]);
    expect(payload.content).not.toContain('"source"');
    expect(payload.content).not.toContain('"span"');
    expect(payload.content).not.toContain('"unknownEntries"');
  });

  it('编辑后的 IR JSON 保留最新 pin 坐标和 property 值', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const movedIR = translateSymbolElementIR(
      toSymbolLibraryIR(library),
      { kind: 'pin', id: 'symbol:TLP250/unit:TLP250_1_1/pin:8:VCC' },
      { x: 0.75, y: -1.25 }
    );
    const editedIR = updateSymbolElementIR(
      movedIR,
      { kind: 'property', id: 'symbol:TLP250/property:Value' },
      { value: 'TLP250_JSON_EDITED' }
    );

    const payload = createKicadSymbolJsonExportPayload(editedIR);
    const json = JSON.parse(payload.content);
    const symbol = json.symbols[0];
    const vcc = symbol.units.flatMap((unit: JsonUnitFixture) => unit.pins).find((pin: JsonPinFixture) => pin.id === 'symbol:TLP250/unit:TLP250_1_1/pin:8:VCC');
    const valueProperty = symbol.properties.find((property: JsonPropertyFixture) => property.key === 'Value');

    expect(vcc?.at).toMatchObject({ x: 10.91, y: 6.37, rotation: 180 });
    expect(valueProperty?.value).toBe('TLP250_JSON_EDITED');
  });

  it('JSON 导出文件名清理路径、非法字符和已存在扩展名', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const ir = toSymbolLibraryIR(library);

    expect(createKicadSymbolJsonExportFilename(ir, '../../Bad Symbol?.json')).toBe('Bad_Symbol.json');
    expect(createKicadSymbolJsonExportFilename(ir, '/tmp/TLP250.kicad_sym')).toBe('TLP250.json');
    expect(createKicadSymbolJsonExportPayload(ir, { filename: 'TLP250.json' }).filename).toBe('TLP250.json');
  });

  it('通过 SDK artifact contract 生成 GSch 符号库下载内容', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const payload = createGschSymbolExportPayload(toSymbolLibraryIR(library));
    const reparsed = parseGschSymbolLibrary(payload.content);

    expect(payload.filename).toBe('TLP250.gsch_symbol_lib');
    expect(payload.mimeType).toBe('application/x-gsch-symbol-library;charset=utf-8');
    expect(payload.content).toContain('(gsch_symbol_lib');
    expect(payload.content).toContain('(generator gsch_symbol_editor)');
    expect(payload.content.endsWith('\n')).toBe(true);
    expect(payload.sizeBytes).toBe(new TextEncoder().encode(payload.content).byteLength);
    expect(reparsed.symbols[0]?.name).toBe('TLP250');
  });

  it.each([
    { source: fourXxxSource, filename: '4xxx', output: '4xxx.gsch_symbol_lib', knownSymbol: '4001' },
    { source: seventyFourSource, filename: '74xGxx', output: '74xGxx.gsch_symbol_lib', knownSymbol: '74AUC1G74' }
  ])('无扩展名 $filename 导入 payload 会驱动 GSch 导出文件名', ({ source, filename, output, knownSymbol }) => {
    const importPayload = parseSymbolWorkbenchImportContent(source, filename);
    const payload = createGschSymbolExportPayload(importPayload.library, { filename: importPayload.filename });
    const reparsed = parseGschSymbolLibrary(payload.content);

    expect(importPayload.filename).toBe(filename);
    expect(payload.filename).toBe(output);
    expect(payload.mimeType).toBe('application/x-gsch-symbol-library;charset=utf-8');
    expect(payload.content).toContain('(gsch_symbol_lib');
    expect(payload.content.endsWith('\n')).toBe(true);
    expect(payload.sizeBytes).toBe(new TextEncoder().encode(payload.content).byteLength);
    expect(reparsed.symbols.find((symbol) => symbol.name === knownSymbol)).toBeDefined();
  });

  it('生成每符号独立的 DISA SymbolPackage .json.dsym 下载内容', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const ir = toSymbolLibraryIR(library);
    const payloads = createDisaSymbolJsonExportPayloads(ir);
    const json = JSON.parse(payloads[0]?.content ?? '{}');

    expect(payloads).toHaveLength(1);
    expect(payloads[0]?.filename).toBe('TLP250.json.dsym');
    expect(payloads[0]?.mimeType).toBe('application/json;charset=utf-8');
    expect(payloads[0]?.content.endsWith('\n')).toBe(true);
    expect(payloads[0]?.sizeBytes).toBe(new TextEncoder().encode(payloads[0]?.content ?? '').byteLength);
    expect(json.Symbol?.[0]).toMatchObject({ Name: 'TLP250', Purpose: 'Component' });
    expect(json.Pin).toHaveLength(8);
    validateDisaSymbolPackageJson(json);
  });

  it('生成每符号独立的 DISA SymbolPackage .xml.dsym 下载内容', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const ir = toSymbolLibraryIR(library);
    const payloads = createDisaSymbolXmlExportPayloads(ir);
    const parsed = parseDisaSymbolPackageXml(payloads[0]?.content ?? '');
    const imported = toSymbolLibraryIRFromDisa(parsed.packageJson);

    expect(payloads).toHaveLength(1);
    expect(payloads[0]?.filename).toBe('TLP250.xml.dsym');
    expect(payloads[0]?.mimeType).toBe('application/xml;charset=utf-8');
    expect(payloads[0]?.content).toContain('<Symbol>');
    expect(payloads[0]?.content).toContain('<Pin>');
    expect(payloads[0]?.sizeBytes).toBe(new TextEncoder().encode(payloads[0]?.content ?? '').byteLength);
    expect(blockingCodes(parsed.diagnostics)).toEqual([]);
    expect(blockingCodes(imported.diagnostics)).toEqual([]);
    expect(imported.library.symbols[0]?.name).toBe('TLP250');
  });

  it('DISA JSON 导出文件名清理路径、非法字符和已存在扩展名', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const symbol = toSymbolLibraryIR(library).symbols[0];

    expect(symbol).toBeDefined();
    if (!symbol) {
      return;
    }

    expect(createDisaSymbolJsonExportFilename(symbol, '../../Bad Symbol?.json.dsym')).toBe('Bad_Symbol.json.dsym');
    expect(createDisaSymbolJsonExportFilename(symbol, '/tmp/TLP250.kicad_sym')).toBe('TLP250.json.dsym');
    expect(createDisaSymbolJsonExportFilename(symbol, 'TLP250.json')).toBe('TLP250.json.dsym');
  });

  it('DISA XML 导出文件名清理路径、非法字符和已存在扩展名', () => {
    const library = parseKicadSymbolLibrary(tlp250Source);
    const symbol = toSymbolLibraryIR(library).symbols[0];

    expect(symbol).toBeDefined();
    if (!symbol) {
      return;
    }

    expect(createDisaSymbolXmlExportFilename(symbol, '../../Bad Symbol?.xml.dsym')).toBe('Bad_Symbol.xml.dsym');
    expect(createDisaSymbolXmlExportFilename(symbol, '/tmp/TLP250.json.dsym')).toBe('TLP250.xml.dsym');
    expect(createDisaSymbolXmlExportFilename(symbol, 'TLP250.xml')).toBe('TLP250.xml.dsym');
  });
});

function lineCount(source: string): number {
  return source.split('\n').length - (source.endsWith('\n') ? 1 : 0);
}

function totalPinCount(symbol: KicadSymbolAst | undefined): number {
  return symbol?.units.reduce((total, unit) => total + unit.pins.length, 0) ?? 0;
}

interface JsonUnitFixture {
  readonly pins: readonly JsonPinFixture[];
}

interface JsonPinFixture {
  readonly id: string;
  readonly at?: {
    readonly x: number;
    readonly y: number;
    readonly rotation: number;
  };
}

interface JsonPropertyFixture {
  readonly key: string;
  readonly value: string;
}

function findForbiddenKeys(value: unknown, forbiddenKeys: ReadonlySet<string>, path = '$'): string[] {
  if (Array.isArray(value)) {
    return value.flatMap((item, index) => findForbiddenKeys(item, forbiddenKeys, `${path}[${index}]`));
  }

  if (!value || typeof value !== 'object') {
    return [];
  }

  return Object.entries(value).flatMap(([key, child]) => {
    const currentPath = `${path}.${key}`;
    const ownHits = forbiddenKeys.has(key) ? [currentPath] : [];
    return [...ownHits, ...findForbiddenKeys(child, forbiddenKeys, currentPath)];
  });
}

function blockingCodes(diagnostics: readonly { readonly severity: string; readonly code: string }[]): readonly string[] {
  return diagnostics.filter((diagnostic) => diagnostic.severity === 'blocking').map((diagnostic) => diagnostic.code);
}
