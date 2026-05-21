import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import { createKicadApiServer } from '../apps/api/src/server.js';
import { KicadWorkerPool } from '../apps/api/src/worker-pool.js';
import type { KicadExportResultDto, KicadImportResultDto } from '@kicad-interop/sdk';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const tlp250Source = readFileSync(resolve(projectRoot, 'tlp250.kicad_sym'), 'utf8');
const gschSource = readFileSync(resolve(projectRoot, '74xGxx'), 'utf8');

describe('KiCad Node API regressions', () => {
  it('rejects unsupported export target formats at runtime', async () => {
    const server = await createInlineServer();
    try {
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
          targetFormat: 'unknown-export-format',
          fileName: 'tlp250.kicad_sym'
        }
      });
      const exportBody = exported.json<KicadExportResultDto>();

      expect(exported.statusCode).toBe(400);
      expect(exportBody.ok).toBe(false);
      if (exportBody.ok) {
        throw new Error('Expected export to fail');
      }
      expect(exportBody.diagnostics[0]).toMatchObject({
        severity: 'blocking',
        code: 'KICAD_UNSUPPORTED_EXPORT',
        category: 'serializer'
      });
    } finally {
      await server.close();
    }
  });

  it('accepts multipart source fields above the default field size when within the API limit', async () => {
    const maxSourceBytes = 2 * 1024 * 1024;
    const source = `${' '.repeat(1024 * 1024 + 8)}${gschSource}`;
    const server = await createInlineServer({
      limits: {
        maxSourceBytes,
        maxFields: 1,
        maxFiles: 1,
        maxParts: 2
      }
    });
    try {
      const response = await server.inject({
        method: 'POST',
        url: '/api/kicad/import',
        headers: { 'content-type': 'multipart/form-data; boundary=kicad-api-source-field' },
        payload: multipartField('kicad-api-source-field', 'source', source)
      });
      const body = response.json<KicadImportResultDto>();

      expect(response.statusCode).toBe(200);
      expect(body.ok).toBe(true);
      if (!body.ok) {
        throw new Error('Expected multipart source field import to succeed');
      }
      expect(body.document.kind).toBe('symbol-library');
      expect(body.metrics.sourceBytes).toBe(new TextEncoder().encode(source).byteLength);
    } finally {
      await server.close();
    }
  });

  it('returns 413 when multipart source fields exceed maxSourceBytes', async () => {
    const maxSourceBytes = 2 * 1024 * 1024;
    const server = await createInlineServer({
      limits: {
        maxSourceBytes,
        maxFields: 1,
        maxFiles: 1,
        maxParts: 2
      }
    });
    try {
      const response = await server.inject({
        method: 'POST',
        url: '/api/kicad/import',
        headers: { 'content-type': 'multipart/form-data; boundary=kicad-api-source-limit' },
        payload: multipartField('kicad-api-source-limit', 'source', `${' '.repeat(maxSourceBytes + 1)}${gschSource}`)
      });
      const body = response.json<{ readonly diagnostics: readonly { readonly code: string; readonly category: string }[] }>();

      expect(response.statusCode).toBe(413);
      expect(body.diagnostics[0]).toMatchObject({
        code: 'KICAD_HTTP_ERROR',
        category: 'input'
      });
    } finally {
      await server.close();
    }
  });

  it('closes server-owned worker pools and leaves injected pools to the caller', async () => {
    const originalClose = KicadWorkerPool.prototype.close;
    let closeCount = 0;
    KicadWorkerPool.prototype.close = async function closePool(this: KicadWorkerPool): Promise<void> {
      closeCount += 1;
      await originalClose.call(this);
    };

    try {
      const ownedPoolServer = await createKicadApiServer({ workerPoolOptions: { inline: true } });
      await ownedPoolServer.close();
      expect(closeCount).toBe(1);

      const injectedPool = new KicadWorkerPool({ inline: true });
      const injectedPoolServer = await createKicadApiServer({ workerPool: injectedPool });
      await injectedPoolServer.close();
      expect(closeCount).toBe(1);
    } finally {
      KicadWorkerPool.prototype.close = originalClose;
    }
  });
});

async function createInlineServer(options: Parameters<typeof createKicadApiServer>[0] = {}) {
  return createKicadApiServer({
    ...options,
    workerPool: new KicadWorkerPool({ inline: true })
  });
}

function multipartField(boundary: string, name: string, value: string): string {
  return [
    `--${boundary}`,
    `Content-Disposition: form-data; name="${name}"`,
    '',
    value,
    `--${boundary}--`,
    ''
  ].join('\r\n');
}
