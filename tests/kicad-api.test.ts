import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, describe, expect, it } from 'vitest';
import { getParserProvider, parserProviderCatalog, sourceHash } from '../apps/api/src/parser-provider.js';
import { createKicadApiServer, type KicadApiServerOptions } from '../apps/api/src/server.js';
import { KicadWorkerPool } from '../apps/api/src/worker-pool.js';
import type { KicadExportResultDto, KicadImportResultDto } from '@kicad-interop/sdk';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const tlp250Source = readFileSync(resolve(projectRoot, 'tlp250.kicad_sym'), 'utf8');
const schematicSource = readFileSync(resolve(projectRoot, 'MY-STM32/MY-STM32.kicad_sch'), 'utf8');
const gschSource = readFileSync(resolve(projectRoot, '74xGxx'), 'utf8');

const openServers: Awaited<ReturnType<typeof createKicadApiServer>>[] = [];

afterEach(async () => {
  await Promise.all(openServers.splice(0).map((server) => server.close()));
});

describe('KiCad Node API parser provider', () => {
  it('parses symbol libraries through the current TypeScript provider contract', () => {
    const provider = getParserProvider('current-typescript');
    const result = provider.parse({
      source: tlp250Source,
      fileName: 'tlp250.kicad_sym'
    });

    expect(result.ok).toBe(true);
    if (!result.ok) {
      throw new Error('Expected provider import to succeed');
    }
    expect(result.parseProviderId).toBe('current-typescript');
    expect(result.sourceHash).toBe(sourceHash(tlp250Source));
    expect(result.capabilities).toMatchObject({
      parseSymbolLibrary: true,
      parseSchematic: true,
      preserveUnknownNodes: true,
      productionDefault: true
    });
    expect(result.document.kind).toBe('symbol-library');
    expect(result.document.metrics.symbolDefinitionCount).toBeGreaterThan(0);
  });

  it('registers C++ providers as non-default experimental targets until parity gates pass', () => {
    for (const providerId of ['cpp-native', 'cpp-wasm'] as const) {
      expect(parserProviderCatalog[providerId]).toMatchObject({
        parseSymbolLibrary: false,
        parseSchematic: false,
        productionDefault: false,
        maturity: 'experimental'
      });

      const provider = getParserProvider(providerId);
      const result = provider.parse({
        source: tlp250Source,
        fileName: 'tlp250.kicad_sym'
      });

      expect(result.ok).toBe(false);
      expect(result.parseProviderId).toBe(providerId);
      expect(result.capabilities.productionDefault).toBe(false);
      expect(result.diagnostics[0]).toMatchObject({
        severity: 'blocking',
        code: 'KICAD_PROVIDER_UNAVAILABLE',
        category: 'environment'
      });
    }
  });

  it('exports IR-backed JSON and GSch artifacts without leaking CST internals', () => {
    const provider = getParserProvider();
    const parsed = provider.parse({ source: gschSource, fileName: '74xGxx' });
    if (!parsed.ok || parsed.document.kind !== 'symbol-library') {
      throw new Error('Expected GSch fixture to parse');
    }

    const json = provider.serialize({
      kind: 'symbol-library',
      ir: parsed.document.ir,
      targetFormat: 'symbol-ir-json',
      fileName: '74xGxx'
    });
    const gsch = provider.serialize({
      kind: 'symbol-library',
      ir: parsed.document.ir,
      targetFormat: 'gsch-symbol-lib',
      fileName: '74xGxx'
    });

    expect(json.ok).toBe(true);
    expect(gsch.ok).toBe(true);
    if (!json.ok || !gsch.ok) {
      throw new Error('Expected exports to succeed');
    }
    expect(json.artifact.fileName).toBe('74xGxx.json');
    expect(json.artifact.content).not.toContain('sourceText');
    expect(gsch.artifact.fileName).toBe('74xGxx.gsch_sym');
    expect(gsch.artifact.content).toContain('(gsch_symbol_lib');
  });

  it('blocks native KiCad export from pure IR when no source skeleton is present', () => {
    const provider = getParserProvider();
    const parsed = provider.parse({ source: tlp250Source, fileName: 'tlp250.kicad_sym' });
    if (!parsed.ok || parsed.document.kind !== 'symbol-library') {
      throw new Error('Expected symbol fixture to parse');
    }

    const exported = provider.serialize({
      kind: 'symbol-library',
      ir: parsed.document.ir,
      targetFormat: 'kicad-symbol-lib',
      fileName: 'tlp250.kicad_sym'
    });

    expect(exported.ok).toBe(false);
    if (exported.ok) {
      throw new Error('Expected unsupported export to fail');
    }
    expect(exported.diagnostics[0]).toMatchObject({
      severity: 'blocking',
      code: 'KICAD_UNSUPPORTED_EXPORT',
      category: 'serializer'
    });
  });

  it('routes JSON import/export requests through Fastify and inline worker runner', async () => {
    const server = await createInlineServer();
    const imported = await server.inject({
      method: 'POST',
      url: '/api/kicad/import',
      headers: { 'content-type': 'application/json' },
      payload: {
        source: tlp250Source,
        fileName: 'tlp250.kicad_sym'
      }
    });
    const importBody = imported.json<KicadImportResultDto>();

    expect(imported.statusCode).toBe(200);
    expect(importBody.ok).toBe(true);
    if (!importBody.ok || importBody.document.kind !== 'symbol-library') {
      throw new Error('Expected API import to succeed');
    }

    const exported = await server.inject({
      method: 'POST',
      url: '/api/kicad/export',
      headers: { 'content-type': 'application/json' },
      payload: {
        kind: 'symbol-library',
        ir: importBody.document.ir,
        targetFormat: 'gsch-symbol-lib',
        fileName: 'tlp250.kicad_sym'
      }
    });
    const exportBody = exported.json<KicadExportResultDto>();

    expect(exported.statusCode).toBe(200);
    expect(exportBody.ok).toBe(true);
    if (!exportBody.ok) {
      throw new Error('Expected API export to succeed');
    }
    expect(exportBody.artifact.fileName).toBe('tlp250.gsch_sym');
    expect(exportBody.artifact.content).toContain('(gsch_symbol_lib');
  });

  it('lists bundled examples without requiring browser-side raw imports', async () => {
    const server = await createInlineServer();
    const response = await server.inject({
      method: 'GET',
      url: '/api/kicad/examples'
    });
    const body = response.json<{
      readonly examples: readonly {
        readonly id: string;
        readonly fileName: string;
        readonly kind: string;
      }[];
    }>();

    expect(response.statusCode).toBe(200);
    expect(body.examples).toEqual(expect.arrayContaining([
      expect.objectContaining({
        id: 'tlp250-symbol',
        fileName: 'tlp250.kicad_sym',
        kind: 'symbol-library'
      }),
      expect.objectContaining({
        id: 'my-stm32-schematic',
        fileName: 'MY-STM32.kicad_sch',
        kind: 'schematic'
      })
    ]));
  });

  it('serves bundled examples through the same import provider contract', async () => {
    const server = await createInlineServer();
    const symbolResponse = await server.inject({
      method: 'GET',
      url: '/api/kicad/examples/tlp250-symbol'
    });
    const schematicResponse = await server.inject({
      method: 'GET',
      url: '/api/kicad/examples/my-stm32-schematic'
    });
    const symbolBody = symbolResponse.json<KicadImportResultDto & { readonly sourceText?: string }>();
    const schematicBody = schematicResponse.json<KicadImportResultDto & { readonly sourceText?: string }>();

    expect(symbolResponse.statusCode).toBe(200);
    expect(schematicResponse.statusCode).toBe(200);
    expect(symbolBody.ok).toBe(true);
    expect(schematicBody.ok).toBe(true);
    if (!symbolBody.ok || !schematicBody.ok) {
      throw new Error('Expected example API imports to succeed');
    }

    expect(symbolBody.sourceHash).toBe(sourceHash(tlp250Source));
    expect(symbolBody.sourceText).toBe(tlp250Source);
    expect(symbolBody.document.kind).toBe('symbol-library');
    expect(symbolBody.document.ir.symbols).toHaveLength(1);
    expect(symbolBody.metrics.symbolDefinitionCount).toBe(1);
    expect(schematicBody.sourceHash).toBe(sourceHash(schematicSource));
    expect(schematicBody.sourceText).toBe(schematicSource);
    expect(schematicBody.document.kind).toBe('schematic');
    expect(schematicBody.metrics.schematicSymbolInstanceCount).toBeGreaterThan(0);
    expect(schematicBody.metrics.connectionNodeCount).toBeGreaterThan(0);
  });

  it('accepts multipart file import with upload limits', async () => {
    const server = await createInlineServer({
      limits: {
        maxSourceBytes: 1024 * 1024,
        maxFields: 2,
        maxFiles: 1,
        maxParts: 3
      }
    });
    const boundary = 'kicad-api-test-boundary';
    const payload = [
      `--${boundary}`,
      'Content-Disposition: form-data; name="file"; filename="74xGxx"',
      'Content-Type: text/plain',
      '',
      gschSource,
      `--${boundary}--`,
      ''
    ].join('\r\n');
    const response = await server.inject({
      method: 'POST',
      url: '/api/kicad/import',
      headers: { 'content-type': `multipart/form-data; boundary=${boundary}` },
      payload
    });
    const body = response.json<KicadImportResultDto>();

    expect(response.statusCode).toBe(200);
    expect(body.ok).toBe(true);
    if (!body.ok) {
      throw new Error('Expected multipart import to succeed');
    }
    expect(body.document.kind).toBe('symbol-library');
    expect(body.document.metrics.symbolDefinitionCount).toBeGreaterThan(0);
  });

  it('returns stable input diagnostics for oversized text bodies', async () => {
    const server = await createInlineServer({
      limits: {
        maxSourceBytes: 4,
        maxFields: 2,
        maxFiles: 1,
        maxParts: 3
      }
    });
    const response = await server.inject({
      method: 'POST',
      url: '/api/kicad/import',
      headers: { 'content-type': 'text/plain' },
      payload: 'abcdef'
    });
    const body = response.json<{ readonly diagnostics: readonly { readonly category: string; readonly message: string }[] }>();

    expect(response.statusCode).toBe(413);
    expect(body.diagnostics[0]?.category).toBe('input');
    expect(body.diagnostics[0]?.message).toContain('Input exceeds 4 bytes');
  });

  it('keeps eval/oracle providers registered but unavailable for production parsing', () => {
    const provider = getParserProvider('kicadts-eval');
    const result = provider.parse({ source: tlp250Source });

    expect(result.ok).toBe(false);
    expect(result.parseProviderId).toBe('kicadts-eval');
    expect(result.capabilities.maturity).toBe('experimental');
    expect(result.diagnostics[0]?.code).toBe('KICAD_PROVIDER_UNAVAILABLE');
  });
});

async function createInlineServer(options: Omit<KicadApiServerOptions, 'workerPool'> = {}) {
  const server = await createKicadApiServer({
    ...options,
    workerPool: new KicadWorkerPool({ inline: true })
  });
  openServers.push(server);
  return server;
}
