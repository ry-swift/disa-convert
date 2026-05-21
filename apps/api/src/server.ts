import fastify, { type FastifyInstance, type FastifyReply, type FastifyRequest } from 'fastify';
import multipart, { type MultipartFile, type MultipartValue } from '@fastify/multipart';
import { listKicadExamples, readKicadExampleSource } from './examples.js';
import { KICAD_API_DEFAULT_MAX_SOURCE_BYTES } from './parser-provider.js';
import { KicadWorkerPool, type KicadWorkerPoolOptions } from './worker-pool.js';
import type { KicadWorkerTask, KicadWorkerResult } from './worker-core.js';
import type {
  KicadApiDiagnostic,
  KicadExampleImportResultDto,
  KicadExportRequestDto,
  KicadImportRequestDto,
  KicadParseProviderId,
  KicadValidateRequestDto
} from '@kicad-interop/sdk';

export interface KicadApiServerOptions {
  readonly logger?: boolean;
  readonly limits?: KicadApiLimits;
  readonly workerPool?: KicadWorkerPool;
  readonly workerPoolOptions?: KicadWorkerPoolOptions;
}

export interface KicadApiLimits {
  readonly maxSourceBytes: number;
  readonly maxFields: number;
  readonly maxFiles: number;
  readonly maxParts: number;
}

const DEFAULT_LIMITS: KicadApiLimits = {
  maxSourceBytes: KICAD_API_DEFAULT_MAX_SOURCE_BYTES,
  maxFields: 8,
  maxFiles: 1,
  maxParts: 12
};

type KicadTaskRunner = (task: KicadWorkerTask) => Promise<KicadWorkerResult>;
type KicadApiResult = KicadWorkerResult | KicadExampleImportResultDto;

export async function createKicadApiServer(options: KicadApiServerOptions = {}): Promise<FastifyInstance> {
  const limits = options.limits ?? DEFAULT_LIMITS;
  const ownsWorkerPool = options.workerPool === undefined;
  const pool = options.workerPool ?? new KicadWorkerPool(options.workerPoolOptions);
  const runTask: KicadTaskRunner = (task) => pool.run(task);
  const app = fastify({
    logger: options.logger ?? false,
    bodyLimit: limits.maxSourceBytes
  });

  app.addContentTypeParser(/^text\/.*/u, { parseAs: 'string', bodyLimit: limits.maxSourceBytes }, (_request, body, done) => {
    done(null, body);
  });
  app.addContentTypeParser(/^application\/x-(?:kicad|gsch).*/u, { parseAs: 'string', bodyLimit: limits.maxSourceBytes }, (_request, body, done) => {
    done(null, body);
  });

  await app.register(multipart, {
    limits: {
      fileSize: limits.maxSourceBytes,
      fieldSize: limits.maxSourceBytes,
      files: limits.maxFiles,
      fields: limits.maxFields,
      parts: limits.maxParts
    }
  });

  if (ownsWorkerPool) {
    app.addHook('onClose', async () => {
      await pool.close();
    });
  }

  app.get('/api/health', async () => ({ ok: true }));

  app.get('/api/kicad/examples', async () => ({
    examples: listKicadExamples()
  }));

  app.get('/api/kicad/examples/:id', async (request, reply) => {
    const params = request.params as { readonly id?: string };
    const exampleSource = await readKicadExampleSource(params.id ?? '');
    if (!exampleSource) {
      reply.status(404).send({
        ok: false,
        parseProviderId: 'current-typescript',
        capabilities: {
          parseSymbolLibrary: false,
          parseSchematic: false,
          serializeSymbolLibrary: false,
          serializeSchematic: false,
          preserveUnknownNodes: false,
          sourcePreservingRoundTrip: false,
          validationOracle: false,
          productionDefault: false,
          maturity: 'partial'
        },
        diagnostics: [diagnostic('KICAD_EXAMPLE_NOT_FOUND', `Unknown KiCad example: ${params.id ?? ''}`, 'input')]
      });
      return;
    }

    assertSourceLimit(exampleSource.sourceText, limits.maxSourceBytes);
    const result = await runTask({
      kind: 'import',
      request: {
        source: exampleSource.sourceText,
        fileName: exampleSource.example.fileName,
        maxSourceBytes: limits.maxSourceBytes
      }
    });
    const body: KicadExampleImportResultDto = {
      ...result,
      example: exampleSource.example,
      sourceText: exampleSource.sourceText
    } as KicadExampleImportResultDto;
    return sendApiResult(reply, body);
  });

  app.post('/api/kicad/import', {
    schema: {
      body: {
        content: {
          'application/json': {
            schema: {
              type: 'object',
              required: ['source'],
              properties: {
                source: { type: 'string' },
                fileName: { type: 'string' },
                providerId: { type: 'string' },
                maxSourceBytes: { type: 'number' }
              }
            }
          },
          'text/plain': { schema: { type: 'string' } }
        }
      }
    }
  }, async (request, reply) => {
    const importRequest = await readImportRequest(request, limits);
    return sendApiResult(reply, await runTask({ kind: 'import', request: importRequest }));
  });

  app.post('/api/kicad/export', {
    schema: {
      body: {
        type: 'object',
        required: ['kind', 'ir', 'targetFormat'],
        additionalProperties: true,
        properties: {
          kind: { type: 'string' },
          targetFormat: { type: 'string' },
          fileName: { type: 'string' },
          sourceText: { type: 'string' },
          preserveSourceText: { type: 'boolean' },
          providerId: { type: 'string' },
          ir: { type: 'object', additionalProperties: true }
        }
      }
    }
  }, async (request, reply) => {
    return sendApiResult(reply, await runTask({ kind: 'export', request: request.body as KicadExportRequestDto }));
  });

  app.post('/api/kicad/validate', {
    schema: {
      body: {
        type: 'object',
        additionalProperties: true,
        properties: {
          source: { type: 'string' },
          kind: { type: 'string' },
          fileName: { type: 'string' },
          providerId: { type: 'string' },
          ir: { type: 'object', additionalProperties: true },
          checks: { type: 'array', items: { type: 'string' } }
        }
      }
    }
  }, async (request, reply) => {
    return sendApiResult(reply, await runTask({ kind: 'validate', request: request.body as KicadValidateRequestDto }));
  });

  app.setErrorHandler((error, _request, reply) => {
    const statusCode = errorStatusCode(error);
    const errorMessage = error instanceof Error ? error.message : String(error);
    const message = statusCode === 413 ? `Input exceeds ${limits.maxSourceBytes} bytes.` : errorMessage;
    reply.status(statusCode).send({
      ok: false,
      parseProviderId: 'current-typescript',
      capabilities: {
        parseSymbolLibrary: false,
        parseSchematic: false,
        serializeSymbolLibrary: false,
        serializeSchematic: false,
        preserveUnknownNodes: false,
        sourcePreservingRoundTrip: false,
        validationOracle: false,
        productionDefault: false,
        maturity: 'partial'
      },
      diagnostics: [diagnostic(statusCode === 415 ? 'KICAD_UNSUPPORTED_MEDIA_TYPE' : 'KICAD_HTTP_ERROR', message, statusCode >= 500 ? 'environment' : 'input')]
    });
  });

  return app;
}

async function readImportRequest(
  request: FastifyRequest,
  limits: KicadApiLimits
): Promise<KicadImportRequestDto> {
  if (request.isMultipart()) {
    return readMultipartImportRequest(request, limits);
  }

  if (typeof request.body === 'string') {
    assertSourceLimit(request.body, limits.maxSourceBytes);
    const fileName = headerString(request.headers['x-filename']) ?? 'upload.kicad_sym';
    const providerId = providerHeader(request);
    return {
      source: request.body,
      fileName,
      ...(providerId === undefined ? {} : { providerId }),
      maxSourceBytes: limits.maxSourceBytes
    };
  }

  if (isJsonImportBody(request.body)) {
    assertSourceLimit(request.body.source, limits.maxSourceBytes);
    return {
      source: request.body.source,
      ...(request.body.fileName === undefined ? {} : { fileName: request.body.fileName }),
      ...(request.body.providerId === undefined ? {} : { providerId: request.body.providerId }),
      maxSourceBytes: request.body.maxSourceBytes ?? limits.maxSourceBytes
    };
  }

  throw new ApiHttpError(415, 'Use application/json, text/plain or multipart/form-data.');
}

async function readMultipartImportRequest(
  request: FastifyRequest,
  limits: KicadApiLimits
): Promise<KicadImportRequestDto> {
  let source: string | undefined;
  let fileName: string | undefined;
  let providerId: KicadParseProviderId | undefined;
  let fileCount = 0;
  let fieldCount = 0;

  for await (const part of request.parts()) {
    if (part.type === 'file') {
      fileCount += 1;
      if (fileCount > limits.maxFiles) {
        throw new ApiHttpError(413, `Only ${limits.maxFiles} file is allowed.`);
      }
      source = await multipartFileToString(part, limits.maxSourceBytes);
      fileName = part.filename;
    } else {
      fieldCount += 1;
      if (fieldCount > limits.maxFields) {
        throw new ApiHttpError(413, `Only ${limits.maxFields} fields are allowed.`);
      }
      const field = part as MultipartValue;
      if (field.valueTruncated) {
        throw new ApiHttpError(413, `Input exceeds ${limits.maxSourceBytes} bytes.`);
      }
      if (field.fieldname === 'source' && typeof field.value === 'string') {
        source = field.value;
      }
      if (field.fieldname === 'fileName' && typeof field.value === 'string') {
        fileName = field.value;
      }
      if (field.fieldname === 'providerId' && typeof field.value === 'string') {
        providerId = field.value as KicadParseProviderId;
      }
    }
  }

  if (source === undefined) {
    throw new ApiHttpError(400, 'Multipart import requires one file part or a source field.');
  }
  assertSourceLimit(source, limits.maxSourceBytes);
  return {
    source,
    fileName: fileName ?? 'upload.kicad_sym',
    ...(providerId === undefined ? {} : { providerId }),
    maxSourceBytes: limits.maxSourceBytes
  };
}

async function multipartFileToString(part: MultipartFile, maxSourceBytes: number): Promise<string> {
  const chunks: Buffer[] = [];
  let size = 0;
  for await (const chunk of part.file) {
    const buffer = Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk);
    size += buffer.byteLength;
    if (size > maxSourceBytes) {
      throw new ApiHttpError(413, `Input exceeds ${maxSourceBytes} bytes.`);
    }
    chunks.push(buffer);
  }
  return Buffer.concat(chunks).toString('utf8');
}

function sendApiResult(reply: FastifyReply, result: KicadApiResult): void {
  if (result.ok) {
    reply.status(200).send(result);
    return;
  }
  const status = result.diagnostics.some((item) => item.category === 'environment') ? 500 : statusFromDiagnostics(result.diagnostics);
  reply.status(status).send(result);
}

function statusFromDiagnostics(diagnostics: readonly KicadApiDiagnostic[]): number {
  if (diagnostics.some((item) => item.code === 'KICAD_INPUT_TOO_LARGE')) {
    return 413;
  }
  if (diagnostics.some((item) => item.code === 'KICAD_UNSUPPORTED_MEDIA_TYPE')) {
    return 415;
  }
  return 400;
}

function assertSourceLimit(source: string, maxSourceBytes: number): void {
  if (new TextEncoder().encode(source).byteLength > maxSourceBytes) {
    throw new ApiHttpError(413, `Input exceeds ${maxSourceBytes} bytes.`);
  }
}

function isJsonImportBody(body: unknown): body is KicadImportRequestDto {
  return typeof body === 'object'
    && body !== null
    && typeof (body as { source?: unknown }).source === 'string';
}

function providerHeader(request: FastifyRequest): KicadParseProviderId | undefined {
  return headerString(request.headers['x-kicad-parser-provider']) as KicadParseProviderId | undefined;
}

function headerString(value: string | string[] | undefined): string | undefined {
  return Array.isArray(value) ? value[0] : value;
}

function diagnostic(code: string, message: string, category: KicadApiDiagnostic['category']): KicadApiDiagnostic {
  return {
    severity: 'blocking',
    code,
    category,
    message
  };
}

function errorStatusCode(error: unknown): number {
  const statusCode = (error as { statusCode?: unknown })?.statusCode;
  return typeof statusCode === 'number' ? statusCode : 500;
}

class ApiHttpError extends Error {
  readonly statusCode: number;

  constructor(statusCode: number, message: string) {
    super(message);
    this.name = 'ApiHttpError';
    this.statusCode = statusCode;
  }
}
