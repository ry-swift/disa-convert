import { mkdir, readFile, stat, writeFile } from 'node:fs/promises';
import { dirname, resolve } from 'node:path';
import process from 'node:process';
import {
  exportKicadSdkArtifacts,
  inspectKicadSdkSource,
  parseKicadSdkDocument,
  type KicadSdkArtifact,
  type KicadSdkArtifactFormatId,
  type KicadSdkDiagnostic,
  type KicadSdkDocument,
  type KicadSdkInputFormatId,
  type KicadSdkMetrics
} from '@kicad-interop/sdk';
import { convertDisaBatchToKicadSymbolLibrary, isDisaBatchInput } from './cli-disa-batch.js';
import { readDisaBatchDirectoryInput } from './cli-disa-batch-input.js';
import { parseCliArgs } from './cli-runner-args.js';
import {
  CliIoError,
  CliUsageError,
  KICAD_CLI_SCHEMA_VERSION,
  type CliInput,
  type KicadCliArtifactResult,
  type KicadCliCommand,
  type KicadCliIo,
  type KicadCliJsonResult,
  type KicadCliOutputFile,
  type ParsedCliOptions
} from './cli-runner-types.js';

export {
  CliIoError,
  CliUsageError,
  KICAD_CLI_DEFAULT_MAX_SOURCE_BYTES,
  KICAD_CLI_SCHEMA_VERSION,
  type CliInput,
  type KicadCliArtifactResult,
  type KicadCliCommand,
  type KicadCliIo,
  type KicadCliJsonResult,
  type KicadCliOutputFile,
  type ParsedCliOptions
} from './cli-runner-types.js';

/**
 * 执行 CLI 并返回进程退出码；测试可注入 stdin/stdout/stderr，真实 bin 使用 process IO。
 */
export async function runKicadCli(argv = process.argv.slice(2), io: KicadCliIo = {}): Promise<number> {
  try {
    const options = parseCliArgs(argv);
    const input = await readCliInput(options, io);
    const result = await executeCliCommand(options, input, io);
    await writeJson(io, result);
    if (!result.ok) {
      await writeError(io, firstDiagnosticMessage(result.diagnostics, 'KiCad CLI command failed.'));
    }
    return result.exitCode;
  } catch (error) {
    const diagnostic = diagnosticFromCliError(error);
    const exitCode = error instanceof CliIoError ? 3 : 2;
    const result: KicadCliJsonResult = {
      schemaVersion: KICAD_CLI_SCHEMA_VERSION,
      command: 'unknown',
      ok: false,
      exitCode,
      diagnostics: [diagnostic]
    };
    await writeJson(io, result);
    await writeError(io, diagnostic.message);
    return exitCode;
  }
}

async function executeCliCommand(
  options: ParsedCliOptions,
  input: CliInput,
  io: KicadCliIo
): Promise<KicadCliJsonResult> {
  switch (options.command) {
    case 'inspect':
      return inspectCommand(options, input);
    case 'import':
      return importCommand(options, input);
    case 'validate':
      return validateCommand(options, input);
    case 'export':
      return exportOrConvertCommand(options, input, io, false);
    case 'convert':
      return exportOrConvertCommand(options, input, io, true);
  }
}

function inspectCommand(options: ParsedCliOptions, input: CliInput): KicadCliJsonResult {
  const result = inspectKicadSdkSource(input.source, parseOptions(options, input));
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'inspect',
    ok: result.ok,
    exitCode: result.ok ? 0 : 1,
    ...(result.formatId === undefined ? {} : { formatId: result.formatId }),
    ...(result.kind === undefined ? {} : { kind: result.kind }),
    ...(result.metrics === undefined ? {} : { metrics: result.metrics }),
    diagnostics: result.diagnostics
  };
}

function importCommand(options: ParsedCliOptions, input: CliInput): KicadCliJsonResult {
  const result = parseKicadSdkDocument(input.source, parseOptions(options, input));
  if (!result.ok) {
    return failedSdkResult('import', result.diagnostics, result.metrics);
  }

  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'import',
    ok: true,
    exitCode: 0,
    formatId: result.document.formatId,
    kind: result.document.kind,
    metrics: result.metrics,
    diagnostics: result.diagnostics,
    document: {
      kind: result.document.kind,
      formatId: result.document.formatId,
      ir: result.document.ir
    }
  };
}

function validateCommand(options: ParsedCliOptions, input: CliInput): KicadCliJsonResult {
  const result = parseKicadSdkDocument(input.source, parseOptions(options, input));
  if (!result.ok) {
    return failedSdkResult('validate', result.diagnostics, result.metrics);
  }

  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'validate',
    ok: true,
    exitCode: 0,
    formatId: result.document.formatId,
    kind: result.document.kind,
    metrics: result.metrics,
    diagnostics: result.diagnostics
  };
}

async function exportOrConvertCommand(
  options: ParsedCliOptions,
  input: CliInput,
  io: KicadCliIo,
  requireExplicitFormat: boolean
): Promise<KicadCliJsonResult> {
  if (requireExplicitFormat && options.artifactFormats.length === 0) {
    throw new CliUsageError('convert requires at least one --format value.');
  }

  if (isDisaBatchInput(input)) {
    if (!requireExplicitFormat) {
      throw new CliUsageError('DISA directory input requires convert --format kicad-symbol-lib.');
    }
    return exportDisaBatchCommand(options, input, io);
  }

  if (options.compareSource !== undefined) {
    throw new CliUsageError('--compare-source is only supported for DISA directory input.');
  }

  const parsed = parseKicadSdkDocument(input.source, parseOptions(options, input));
  if (!parsed.ok) {
    return failedSdkResult(requireExplicitFormat ? 'convert' : 'export', parsed.diagnostics, parsed.metrics);
  }

  const formats = options.artifactFormats.length > 0 ? options.artifactFormats : undefined;
  const exported = exportKicadSdkArtifacts(parsed.document, {
    ...(formats === undefined ? {} : { formats }),
    ...(options.filename === undefined ? {} : { filename: options.filename }),
    ...(options.space === undefined ? {} : { space: options.space }),
    trailingNewline: true
  });
  const outputFiles = await writeCliArtifacts(exported.artifacts, options, io);
  const includeContent = options.output === undefined || options.output === '-';
  const artifacts = exported.artifacts.map((artifact) => artifactToCliArtifact(artifact, includeContent));
  const diagnostics = exported.diagnostics;
  const ok = exported.ok;
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: requireExplicitFormat ? 'convert' : 'export',
    ok,
    exitCode: ok ? 0 : 1,
    formatId: parsed.document.formatId,
    kind: parsed.document.kind,
    metrics: parsed.metrics,
    diagnostics,
    artifacts,
    ...(outputFiles.length === 0 ? {} : { outputFiles })
  };
}

async function exportDisaBatchCommand(
  options: ParsedCliOptions,
  input: Parameters<typeof convertDisaBatchToKicadSymbolLibrary>[1],
  io: KicadCliIo
): Promise<KicadCliJsonResult> {
  const converted = await convertDisaBatchToKicadSymbolLibrary(options, input, io.cwd ?? process.cwd());
  if (!converted.ok) {
    return converted.result;
  }

  const outputFiles = await writeCliArtifacts(converted.exported.artifacts, options, io);
  const includeContent = options.output === undefined || options.output === '-';
  const artifacts = converted.exported.artifacts.map((artifact) => artifactToCliArtifact(artifact, includeContent));
  const ok = converted.diagnostics.every((diagnostic) => diagnostic.severity !== 'blocking');
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'convert',
    ok,
    exitCode: ok ? 0 : 1,
    formatId: converted.document.formatId,
    kind: converted.document.kind,
    metrics: converted.metrics,
    diagnostics: converted.diagnostics,
    artifacts,
    ...(outputFiles.length === 0 ? {} : { outputFiles })
  };
}

async function writeCliArtifacts(
  artifacts: readonly KicadSdkArtifact[],
  options: ParsedCliOptions,
  io: KicadCliIo
): Promise<readonly KicadCliOutputFile[]> {
  if (options.output === undefined || options.output === '-') {
    return [];
  }

  const cwd = io.cwd ?? process.cwd();
  if (artifacts.length === 1) {
    const artifact = artifacts[0]!;
    const outputPath = await resolveSingleArtifactOutputPath(resolve(cwd, options.output), artifact);
    await writeTextFile(outputPath, artifact.content);
    return [{
      path: outputPath,
      filename: artifact.filename,
      formatId: artifact.formatId,
      sizeBytes: artifact.sizeBytes
    }];
  }

  const outputDirectory = resolve(cwd, options.output);
  await mkdir(outputDirectory, { recursive: true });
  const outputFiles: KicadCliOutputFile[] = [];
  for (const artifact of artifacts) {
    const outputPath = resolve(outputDirectory, artifact.filename);
    await writeTextFile(outputPath, artifact.content);
    outputFiles.push({
      path: outputPath,
      filename: artifact.filename,
      formatId: artifact.formatId,
      sizeBytes: artifact.sizeBytes
    });
  }
  return outputFiles;
}

async function resolveSingleArtifactOutputPath(outputPath: string, artifact: KicadSdkArtifact): Promise<string> {
  try {
    const outputStat = await stat(outputPath);
    return outputStat.isDirectory() ? resolve(outputPath, artifact.filename) : outputPath;
  } catch (error) {
    if (isFileNotFoundError(error)) {
      return outputPath;
    }
    throw new CliIoError(`Failed to inspect output path "${outputPath}": ${errorMessage(error)}`);
  }
}

async function readCliInput(options: ParsedCliOptions, io: KicadCliIo): Promise<CliInput> {
  const inputPath = options.input;
  const cwd = io.cwd ?? process.cwd();
  if (inputPath !== undefined && inputPath !== '-') {
    const batchInput = await readDisaBatchDirectoryInput(inputPath, options, cwd);
    if (batchInput) {
      return batchInput;
    }
  }

  const source = inputPath === undefined || inputPath === '-'
    ? await readStdin(io)
    : await readTextFile(resolve(cwd, inputPath));
  const sourceBytes = byteLength(source);
  if (sourceBytes > options.maxBytes) {
    throw new CliIoError(`Input exceeds ${options.maxBytes} bytes: ${sourceBytes} bytes received.`);
  }

  return {
    source,
    sourceBytes,
    ...(inputPath === undefined || inputPath === '-' ? {} : { fileName: inputPath })
  };
}

function parseOptions(options: ParsedCliOptions, input: CliInput): {
  readonly format?: KicadSdkInputFormatId;
  readonly fileName?: string;
} {
  return {
    ...(options.inputFormat === undefined ? {} : { format: options.inputFormat }),
    ...(input.fileName === undefined ? {} : { fileName: input.fileName })
  };
}

function failedSdkResult(
  command: KicadCliCommand,
  diagnostics: readonly KicadSdkDiagnostic[],
  metrics: KicadSdkMetrics | undefined
): KicadCliJsonResult {
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command,
    ok: false,
    exitCode: 1,
    ...(metrics === undefined ? {} : { metrics }),
    diagnostics
  };
}

function artifactToCliArtifact(artifact: KicadSdkArtifact, includeContent: boolean): KicadCliArtifactResult {
  return {
    formatId: artifact.formatId,
    filename: artifact.filename,
    contentType: artifact.contentType,
    sizeBytes: artifact.sizeBytes,
    diagnostics: artifact.diagnostics,
    ...(includeContent ? { content: artifact.content } : {})
  };
}

async function readTextFile(path: string): Promise<string> {
  try {
    return await readFile(path, 'utf8');
  } catch (error) {
    throw new CliIoError(`Failed to read input file "${path}": ${errorMessage(error)}`);
  }
}

async function writeTextFile(path: string, content: string): Promise<void> {
  try {
    await mkdir(dirname(path), { recursive: true });
    await writeFile(path, content, 'utf8');
  } catch (error) {
    throw new CliIoError(`Failed to write output file "${path}": ${errorMessage(error)}`);
  }
}

async function readStdin(io: KicadCliIo): Promise<string> {
  if (io.readStdin) {
    return io.readStdin();
  }

  const chunks: Buffer[] = [];
  for await (const chunk of process.stdin) {
    chunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
  }
  return Buffer.concat(chunks).toString('utf8');
}

async function writeJson(io: KicadCliIo, result: KicadCliJsonResult): Promise<void> {
  await (io.writeStdout ?? ((text: string) => process.stdout.write(text)))(`${JSON.stringify(result, null, 2)}\n`);
}

async function writeError(io: KicadCliIo, message: string): Promise<void> {
  await (io.writeStderr ?? ((text: string) => process.stderr.write(text)))(`${message}\n`);
}

function diagnosticFromCliError(error: unknown): KicadSdkDiagnostic {
  return {
    severity: 'blocking',
    code: error instanceof CliIoError ? 'CLI_IO_ERROR' : 'CLI_USAGE',
    message: errorMessage(error)
  };
}

function firstDiagnosticMessage(diagnostics: readonly KicadSdkDiagnostic[], fallback: string): string {
  return diagnostics.find((diagnostic) => diagnostic.severity === 'blocking')?.message
    ?? diagnostics[0]?.message
    ?? fallback;
}

function errorMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function isFileNotFoundError(error: unknown): boolean {
  return error instanceof Error && 'code' in error && error.code === 'ENOENT';
}

function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}
